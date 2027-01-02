#include "semantic/semantic.hpp"
#include "shared/HIRNode.hpp"
#include "shared/nodes.h"
#include "SymbolTable/SymbolTable.hpp"
#include "HIRGen/HIRGen.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"

#include "utils/error_handler/error.h"
unsigned __int128 SA_parse_u128(const char *str, int *ok);
__int128 SA_parse_i128(const char *str, int *ok);


bool isVariadicBuiltin(const char *name) {
  if (!name) {
    return false;
  }

  BuiltinFunction *builtin = BuiltinRegistry::instance().lookup(name);
  if (!builtin) {
    return false;
  }

  for (auto *param : builtin->param_types) {
    if (param && param->type->base == UNKNOWN) {
      return true;
    }
  }

  return false;
}

bool hasImplicitReceiver(FnSymbol *fnSymbol) {
  return fnSymbol && fnSymbol->node_ptr &&
         !fnSymbol->node_ptr->as<ASTFnDef>().otherInfo->owner.empty() &&
         !fnSymbol->node_ptr->as<ASTFnDef>().otherInfo->isStatic;
}

size_t countFixedBuiltinParams(const char *name) {
  if (!name) {
    return 0;
  }

  BuiltinFunction *builtin = BuiltinRegistry::instance().lookup(name);
  if (!builtin) {
    return 0;
  }

  size_t fixedParams = 0;
  for (auto *param : builtin->param_types) {
    if (!param || param->type->base == UNKNOWN) {
      break;
    }
    ++fixedParams;
  }

  return fixedParams;
}

struct VarargCallState {
  HIRNode *callNode;
  bool isBuiltinVararg;
  size_t fixedParamCount;
  bool hasUserVarargs;
  size_t fixedUserParamCount;
  size_t userParamOffset;
  FnSymbol *fnSymbol;
  std::vector<SA::Type *> varargTypes;
  std::vector<std::vector<HIRNode *>> varargGroups;
  std::vector<HIRNode *> *packedArgs = nullptr;
  size_t currentGroup = 0;
  size_t argIndex = 0;
};

// Collect inner types for variadic user parameters (in declaration order)
std::vector<SA::Type *> collectVarargTypes(FnSymbol *fnSymbol,
                                           size_t fixedParamCount) {
  std::vector<SA::Type *> types;
  if (!fnSymbol || !fnSymbol->params) return types;
  for (int i = fixedParamCount; i < fnSymbol->paramCount; ++i) {
    if (fnSymbol->params[i].is_variadic) {
      SA::Type *innerType = fnSymbol->params[i].type
                                ? fnSymbol->params[i].type->inner
                                : nullptr;
      types.push_back(innerType);
    }
  }
  return types;
}

// Distribute a lowered argument into either builtin packed vector, one of the
// user variadic groups, or append directly to the call args when not variadic.
void distributeArg(HIRNode *loweredArg, VarargCallState &state) {
  if (!loweredArg) return;
  const size_t argIndex = state.argIndex++;

  if (state.isBuiltinVararg && argIndex >= state.fixedParamCount) {
    if (!state.packedArgs)
      state.packedArgs = new std::vector<HIRNode *>();
    state.packedArgs->push_back(loweredArg);
    return;
  }

  if (state.hasUserVarargs && argIndex >= state.fixedUserParamCount) {
    if (state.varargTypes.empty()) {
      // fallback to packed
      if (!state.packedArgs)
        state.packedArgs = new std::vector<HIRNode *>();
      state.packedArgs->push_back(loweredArg);
      return;
    }

    size_t group = state.currentGroup;
    while (group < state.varargTypes.size() &&
           !(state.varargTypes[group] == nullptr ||
             (loweredArg->type &&
              Semantic::typesAreCompatible(loweredArg->type,
                                           state.varargTypes[group])))) {
      ++group;
    }
    if (group >= state.varargGroups.size()) {
      state.varargGroups.back().push_back(loweredArg);
      state.currentGroup = state.varargGroups.size() - 1;
    } else {
      state.varargGroups[group].push_back(loweredArg);
      state.currentGroup = group;
    }
    return;
  }

  // Non-variadic: append to call args
  if (state.callNode->as<HIRCall>().args)
    state.callNode->as<HIRCall>().args->push_back(loweredArg);
}

HIRNode *makeVarargList(std::vector<HIRNode *> *elements,
                        SA::Type *innerType) {
  HIRNode *varargList = makeHIRNode(SA::currentArena(), ASTKind::AST_LIST);
  varargList->as<HIRElement>().elements = elements;
  varargList->type = SA::currentArena().make<SA::Type>(LIST, nullptr);
  varargList->type->inner = innerType;
  varargList->type->size = elements->size();
  varargList->isSlice = true;
  return varargList;
}

void appendVarargGroup(const VarargCallState &state, size_t groupIndex) {
  const auto &group = state.varargGroups[groupIndex];
  auto *elements = new std::vector<HIRNode *>(group.begin(), group.end());
  state.callNode->as<HIRCall>().args->push_back(
      makeVarargList(elements, state.varargTypes[groupIndex]));
}

SA::Type *packedVarargType(const VarargCallState &state) {
  if (!state.fnSymbol || !state.fnSymbol->params ||
      state.fixedUserParamCount + state.userParamOffset >=
          state.fnSymbol->paramCount) {
    return nullptr;
  }

  SA::Type *paramType = state.fnSymbol->params[
      state.fixedUserParamCount + state.userParamOffset].type;
  return paramType ? paramType->inner : nullptr;
}

void appendPackedVarargs(const VarargCallState &state) {
  state.callNode->as<HIRCall>().args->push_back(
      makeVarargList(state.packedArgs, packedVarargType(state)));
}

void appendBuiltinVarargs(const VarargCallState &state) {
  state.callNode->as<HIRCall>().args->push_back(makeVarargList(state.packedArgs, nullptr));
}

// Emit user variadic arguments as slice values.
void appendUserVarargs(const VarargCallState &state) {
  if (!state.callNode) return;

  if (!state.varargGroups.empty()) {
    for (size_t i = 0; i < state.varargGroups.size(); ++i) {
      appendVarargGroup(state, i);
    }
    return;
  }

  if (state.packedArgs)
    appendPackedVarargs(state);
}

VarargCallState makeVarargState(HIRNode *callNode, const char *name,
                                FnSymbol *fnSymbol) {
  const bool isBuiltinVararg = isVariadicBuiltin(name);
  const size_t fixedParamCount =
      isBuiltinVararg ? countFixedBuiltinParams(name) : 0;

  bool hasUserVarargs = false;
  size_t fixedUserParamCount = 0;
  const size_t userParamOffset = hasImplicitReceiver(fnSymbol) ? 1 : 0;
  if (fnSymbol && fnSymbol->params) {
    for (int i = (int)userParamOffset; i < fnSymbol->paramCount; ++i) {
      if (fnSymbol->params[i].is_variadic) {
        hasUserVarargs = true;
        break;
      }
      ++fixedUserParamCount;
    }
  }

  VarargCallState state{
      .callNode = callNode,
      .isBuiltinVararg = isBuiltinVararg,
      .fixedParamCount = fixedParamCount,
      .hasUserVarargs = hasUserVarargs,
      .fixedUserParamCount = fixedUserParamCount,
      .userParamOffset = userParamOffset,
      .fnSymbol = fnSymbol,
      .varargTypes = collectVarargTypes(
          fnSymbol, fixedUserParamCount + userParamOffset)};
  state.varargGroups.resize(state.varargTypes.size());
  return state;
}

HIRNode *makeCallNode(ASTNode *node) {
  HIRNode *callNode = makeHIRNode(SA::currentArena(), ASTKind::AST_CALL);
  auto &call = callNode->as<HIRCall>();
  const auto &srcCall = node->as<ASTCall>();
  call.targetFb = !srcCall.otherInfo->resolvedName.empty() ? srcCall.otherInfo->resolvedName
                                                : srcCall.name;
  call.args = new std::vector<HIRNode *>();
  return callNode;
}

void lowerArgs(HIRGenerator &generator, ASTNode *node,
               VarargCallState &state) {
  const auto &srcCall = node->as<ASTCall>();
  for (ASTNode *argExpr : srcCall.args) {
    HIRNode *loweredArg = generator.generate(argExpr);
    distributeArg(loweredArg, state);
  }
}

void appendCallVarargs(HIRGenerator &generator, const VarargCallState &state) {
  if (state.hasUserVarargs) {
    appendUserVarargs(state);
  } else if (state.isBuiltinVararg && state.packedArgs &&
             !state.packedArgs->empty()) {
    appendBuiltinVarargs(state);
  }
}

HIRNode *HIRGenerator::emitCall(ASTNode *node) {
  const auto &srcCall = node->as<ASTCall>();
  HIRNode *callNode = makeCallNode(node);
  const std::string &targetName = !srcCall.otherInfo->resolvedName.empty()
                                      ? srcCall.otherInfo->resolvedName
                                      : srcCall.name;
  FnSymbol *fnSymbol = ctx->sym.fnFind(targetName.c_str());
  VarargCallState state =
      makeVarargState(callNode, targetName.c_str(), fnSymbol);
  if (srcCall.otherInfo->receiver && hasImplicitReceiver(fnSymbol)) {
    HIRNode *receiver = generate(srcCall.otherInfo->receiver);
    if (receiver &&
        !(receiver->type && receiver->type->kind == SA::PRIMITIVE &&
          receiver->type->base == PTR)) {
      auto *address = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
      auto &addrBin = address->as<HIRBinary>();
      addrBin.op = OP_ADDR;
      addrBin.left = receiver;
      address->type = ctx->arena.make<SA::Type>(PTR, receiver->type);
      address->loc = srcCall.otherInfo->receiver->loc;
      receiver = address;
    }
    if (receiver)
      callNode->as<HIRCall>().args->push_back(receiver);
  }
  lowerArgs(*this, node, state);
  appendCallVarargs(*this, state);

  callNode->type = node->type;
  callNode->loc = node->loc;
  return callNode;
}
