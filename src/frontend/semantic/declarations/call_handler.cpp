#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "frontend/ast/ast.h"
#include "utils/error_handler/error.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace {

int countCallArguments(const std::vector<ASTNode *> *args) {
  return args ? static_cast<int>(args->size()) : 0;
}

bool hasVariadicBuiltinParameter(const BuiltinFunction *builtin) {
  return builtin &&
         std::any_of(builtin->param_types.begin(), builtin->param_types.end(),
                     [](const auto *param) {
                       return param && param->type->base == UNKNOWN;
                     });
}

struct UserParameterInfo {
  bool hasVariadic = false;
  size_t fixedCount = 0;
};

UserParameterInfo inspectUserParameters(FnSymbol *function,
                                        int parameterOffset) {
  UserParameterInfo info;
  if (!function || parameterOffset >= function->paramCount)
    return info;

  auto first = function->params + parameterOffset;
  auto last = function->params + function->paramCount;
  const auto variadic =
      std::find_if(first, last, [](const SA::Param &param) {
        return param.is_variadic;
      });
  info.hasVariadic = variadic != last;
  info.fixedCount = std::distance(first, variadic);
  return info;
}

} // namespace

bool Semantic::resolveCallTarget(ASTNode *n, std::string &lookupName) {
  auto &call = n->as<ASTCall>();
  if (call.otherInfo->receiver && call.otherInfo->receiver->kind == AST_VAR &&
      !call.otherInfo->receiver->as<std::string>().empty()) {
    const std::string &receiverName = call.otherInfo->receiver->as<std::string>();
    const bool staticSelf =
        currFnStatic && !currClass.empty() && receiverName == "self" &&
        !ctx->sym.findSym("self");
    const bool classReceiver =
        ctx->sym.structExists(receiverName) == SUCCESS &&
        !ctx->sym.findSym(receiverName.c_str());
    if (staticSelf || classReceiver) {
      const std::string owner = staticSelf ? currClass : receiverName;
      const std::string methodName = owner + "::" + call.name;
      FnSymbol *method = ctx->sym.fnFind(methodName.c_str());
      if (method) {
        if (!method->node_ptr || !method->node_ptr->as<ASTFnDef>().otherInfo->isStatic) {
          panic(n->loc, SEM_OTHER_ERROR,
                "Instance methods require an object receiver");
          return false;
        }
        call.otherInfo->staticOwner = owner;
        ast_free(call.otherInfo->receiver);
        call.otherInfo->receiver = nullptr;
      }
    }
  }

  lookupName = call.name;
  if (!call.otherInfo->staticOwner.empty()) {
    lookupName = call.otherInfo->staticOwner + "::" + call.name;
    if (call.otherInfo->resolvedName.empty())
      call.otherInfo->resolvedName = lookupName;
  }
  if (!call.otherInfo->receiver && !currClass.empty()) {
    const std::string classMethodName = currClass + "::" + call.name;
    FnSymbol *method = ctx->sym.fnFind(classMethodName.c_str());
    if (method) {
      lookupName = classMethodName;
      if (call.otherInfo->resolvedName.empty())
        call.otherInfo->resolvedName = lookupName;
      if (method->node_ptr && !method->node_ptr->as<ASTFnDef>().otherInfo->isStatic)
        call.otherInfo->receiver = newVar("self", UNKNOWN, n->loc);
    }
  }
  if (call.otherInfo->receiver) {
    SA::Type *receiverType = checkExpr(call.otherInfo->receiver);
    if (!receiverType || receiverType->isPoisonTy())
      return false;
    if (receiverType->kind != SA::USER_DEFINED || !receiverType->objType) {
      panic(n->loc, SEM_OTHER_ERROR,
            "Method calls require an instance of a class");
      return false;
    }
    lookupName = *receiverType->objType + "::" + call.name;
    FnSymbol *method = ctx->sym.fnFind(lookupName.c_str());
    if (method && method->node_ptr->as<ASTFnDef>().otherInfo->isStatic) {
      warn(n->loc, (warnc_t)SEM_OTHER_ERROR,
            "Static methods must be called with Class::method, the function called will be droped");
    }
    if (call.otherInfo->resolvedName.empty())
      call.otherInfo->resolvedName = lookupName;
  }
  return true;
}

bool Semantic::checkCallArguments(ASTNode *n, const ResolvedSig &sig,
                                  FnSymbol *f, int parameterOffset) {
  const auto &call = n->as<ASTCall>();
  BuiltinFunction *builtin =
      call.otherInfo->receiver ? nullptr
                    : BuiltinRegistry::instance().lookup(call.name.c_str());
  const UserParameterInfo userParameters =
      inspectUserParameters(f, parameterOffset);

  if (hasVariadicBuiltinParameter(builtin))
    return checkBuiltinVariadicCallArguments(n);
  if (userParameters.hasVariadic)
    return checkUserVariadicCallArguments(n, f, parameterOffset,
                                          userParameters.fixedCount);
  return checkNonVariadicCallArguments(n, sig, f, parameterOffset);
}

bool Semantic::checkCallArgument(ASTNode *call, ASTNode *argument,
                                 SA::Type *expected) {
  if (expected && expected->base != UNKNOWN && isNumeric(expected->base))
    forceNumericType(argument, expected->base);

  SA::Type *actual = checkExpr(argument, expected);
  if (!actual || actual->isPoisonTy())
    return false;
  if (expected && expected->base != UNKNOWN &&
      !typesAreCompatible(actual, expected)) {
    panic(call->loc, SEM_ARG_TYPE_MISMATCH, call->as<ASTCall>().name);
    return false;
  }
  return true;
}

bool Semantic::checkNonVariadicCallArguments(ASTNode *n,
                                             const ResolvedSig &sig,
                                             FnSymbol *f,
                                             int parameterOffset) {
  const auto &call = n->as<ASTCall>();
  const int argc = countCallArguments(call.args);
  if (argc != (int)sig.paramCount) {
    panic(n->loc, SEM_ARGC_MISMATCH, call.name);
    return false;
  }

  BuiltinFunction *b =
      call.otherInfo->receiver ? nullptr
                    : BuiltinRegistry::instance().lookup(call.name.c_str());
  for (int i = 0; i < (int)sig.paramCount; ++i) {
    ASTNode *current = (*call.args)[i];
    SA::Type *expected = nullptr;
    if (f && i + parameterOffset < f->paramCount) {
      expected = f->params[i + parameterOffset].type;
    } else if (b && i < (int)b->param_types.size()) {
      expected = b->param_types[i]->type;
    }

    if (!checkCallArgument(n, current, expected))
      return false;
  }
  return true;
}

bool Semantic::checkBuiltinVariadicCallArguments(ASTNode *n) {
  const auto &call = n->as<ASTCall>();
  BuiltinFunction *builtin =
      BuiltinRegistry::instance().lookup(call.name.c_str());
  if (!builtin)
    return false;

  size_t fixedParamCount = 0;
  for (auto *param : builtin->param_types) {
    if (!param || param->type->base == UNKNOWN)
      break;
    ++fixedParamCount;
  }

  const size_t argc = call.args ? call.args->size() : 0;
  if (argc < fixedParamCount) {
    panic(n->loc, SEM_ARGC_MISMATCH, call.name);
    return false;
  }

  for (size_t i = 0; i < fixedParamCount; ++i) {
    if (!checkCallArgument(n, (*call.args)[i],
                           builtin->param_types[i]->type))
      return false;
  }

  SA::Type *variadicType = builtin->param_types.empty()
                               ? nullptr
                               : builtin->param_types.back()->type;
  for (size_t i = fixedParamCount; i < argc; ++i) {
    if (!checkCallArgument(n, (*call.args)[i], variadicType))
      return false;
  }
  return true;
}

bool Semantic::checkUserVariadicCallArguments(ASTNode *n, FnSymbol *f,
                                               int parameterOffset,
                                               size_t fixedParamCount) {
  const auto &call = n->as<ASTCall>();
  std::vector<SA::Type *> variadicTypes;
  for (int i = fixedParamCount + parameterOffset; i < f->paramCount; ++i) {
    if (f->params[i].is_variadic) {
      SA::Type *inner = f->params[i].type ? f->params[i].type->inner : nullptr;
      variadicTypes.push_back(inner);
    }
  }

  const int argc = countCallArguments(call.args);
  if (argc < (int)fixedParamCount) {
    panic(n->loc, SEM_ARGC_MISMATCH, call.name);
    return false;
  }

  for (size_t i = 0; i < fixedParamCount; ++i) {
    if (!checkCallArgument(n, (*call.args)[i],
                           f->params[i + parameterOffset].type))
      return false;
  }

  size_t currentGroup = 0;
  std::vector<bool> groupHasArgument(variadicTypes.size(), false);
  for (int i = static_cast<int>(fixedParamCount); i < argc; ++i) {
    ASTNode *currentArgument = (*call.args)[i];
    SA::Type *noHint = nullptr;
    SA::Type *actual = checkExpr(currentArgument, noHint);
    if (!actual || actual->isPoisonTy())
      return false;

    size_t group = currentGroup;
    for (; group < variadicTypes.size(); ++group) {
      SA::Type *expected = variadicTypes[group];
      if (!expected || expected->base == UNKNOWN || expected->base == ANY ||
          typesAreCompatible(actual, expected))
        break;
    }
    if (variadicTypes.empty()) {
      panic(n->loc, SEM_ARGC_MISMATCH, call.name);
      return false;
    }
    if (group >= variadicTypes.size())
      group = variadicTypes.size() - 1;

    SA::Type *expected = variadicTypes[group];
    if (expected && expected->base == LIST) {
      if (!typesAreCompatible(actual, expected)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, call.name);
        return false;
      }
    } else {
      if (expected && expected->base != UNKNOWN && isNumeric(expected->base))
        forceNumericType(currentArgument, expected->base);

      SA::Type *checked = checkExpr(currentArgument, expected);
      if (!checked || checked->isPoisonTy())
        return false;
      if (expected && expected->base != UNKNOWN && expected->base != ANY &&
          !typesAreCompatible(checked, expected)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, call.name);
        return false;
      }
    }

    groupHasArgument[group] = true;
    currentGroup = group;
  }

  if (variadicTypes.size() > 1) {
    if (!std::all_of(groupHasArgument.begin(), groupHasArgument.end(),
                     [](bool hasArgument) { return hasArgument; })) {
      panic(n->loc, SEM_ARGC_MISMATCH, call.name);
      return false;
    }
  }
  return true;
}

SA::Type *Semantic::call(ASTNode *n) {
  if (!n)
    return nullptr;
  auto &call = n->as<ASTCall>();
  if (call.name.empty())
    return nullptr;

  std::string lookupName;
  if (!resolveCallTarget(n, lookupName))
    return nullptr;

  // Special handling for built-in 'len' property
  if (!call.otherInfo->receiver && call.name == "len") {
    if (!call.args || call.args->size() != 1) {
      panic(n->loc, SEM_ARGC_MISMATCH, "len");
      return nullptr;
    }
    SA::Type *argType = checkExpr((*call.args)[0]);
    if (!argType || argType->isPoisonTy())
      return argType;
    if (argType->base != LIST) {
      panic(n->loc, SEM_INDEX_NOT_ARRAY, "len() expects a list argument");
      return nullptr;
    }
    n->type = new SA::Type(I32, nullptr);
    return n->type;
  }

  ResolvedSig sig = getCallSig(lookupName.c_str());
  FnSymbol *f = ctx->sym.fnFind(lookupName.c_str());
  if (f && f->node_ptr && !f->node_ptr->as<ASTFnDef>().otherInfo->owner.empty()) {
    const auto &method = f->node_ptr->as<ASTFnDef>();
    if (!call.otherInfo->staticOwner.empty() && !method.otherInfo->isStatic) {
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("Instance method '%s' reqiures instance of object '%s'",
                    call.name.c_str(), call.otherInfo->staticOwner.c_str()));
      return nullptr;
    }
    if (method.otherInfo->access != ACCESS_PUBLIC && currClass != method.otherInfo->owner) {
      panic(n->loc, SEM_OTHER_ERROR, "Method is not accessible here");
      return nullptr;
    }
  }
  const int parameterOffset =
      call.otherInfo->receiver && f && f->node_ptr && !f->node_ptr->as<ASTFnDef>().otherInfo->owner.empty() &&
              !f->node_ptr->as<ASTFnDef>().otherInfo->isStatic
          ? 1 : 0;
  sig.paramCount -= parameterOffset;

  if (!sig.exists) {
    panic(n->loc, SEM_CALL_UNDEF_FN, call.name);
    return nullptr;
  }

  if (!checkCallArguments(n, sig, f, parameterOffset))
    return nullptr;

  if (!sig.ret) {
    sig.ret = new SA::Type(UNKNOWN, nullptr);
  }
  n->type = sig.ret;
  return sig.ret;
}
