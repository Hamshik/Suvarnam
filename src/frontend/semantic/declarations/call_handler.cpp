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

ASTNode *callArgument(ASTNode *args) {
  return args && args->kind == AST_SEQ ? args->seq.a : args;
}

ASTNode *nextCallArgument(ASTNode *args) {
  return args && args->kind == AST_SEQ ? args->seq.b : nullptr;
}

int countCallArguments(ASTNode *args) {
  int count = 0;
  for (ASTNode *arg = args; arg; arg = nextCallArgument(arg))
    ++count;
  return count;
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
  if (n->call.receiver && n->call.receiver->kind == AST_VAR &&
      n->call.receiver->var) {
    const std::string receiverName = n->call.receiver->var;
    const bool staticSelf =
        currFnStatic && !currClass.empty() && receiverName == "self" &&
        !ctx->sym.findSym("self");
    const bool classReceiver =
        ctx->sym.structExists(receiverName) == SUCCESS &&
        !ctx->sym.findSym(receiverName.c_str());
    if (staticSelf || classReceiver) {
      const std::string owner = staticSelf ? currClass : receiverName;
      const std::string methodName = owner + "::" + n->call.name;
      FnSymbol *method = ctx->sym.fnFind(methodName.c_str());
      if (method) {
        if (!method->node_ptr || !method->node_ptr->fn_def.isStatic) {
          panic(n->loc, SEM_OTHER_ERROR,
                "Instance methods require an object receiver");
          return false;
        }
        n->call.staticOwner = strdup(owner.c_str());
        ast_free(n->call.receiver);
        n->call.receiver = nullptr;
      }
    }
  }

  lookupName = n->call.name;
  if (n->call.staticOwner) {
    lookupName = std::string(n->call.staticOwner) + "::" + n->call.name;
    if (!n->call.resolvedName)
      n->call.resolvedName = strdup(lookupName.c_str());
  }
  if (!n->call.receiver && !currClass.empty()) {
    const std::string classMethodName = currClass + "::" + n->call.name;
    FnSymbol *method = ctx->sym.fnFind(classMethodName.c_str());
    if (method) {
      lookupName = classMethodName;
      if (!n->call.resolvedName)
        n->call.resolvedName = strdup(lookupName.c_str());
      if (method->node_ptr && !method->node_ptr->fn_def.isStatic)
        n->call.receiver = newVar("self", UNKNOWN, n->loc);
    }
  }
  if (n->call.receiver) {
    SA::Type *receiverType = checkExpr(n->call.receiver);
    if (!receiverType || receiverType->isPoisonTy())
      return false;
    if (receiverType->kind != SA::USER_DEFINED || !receiverType->objType) {
      panic(n->loc, SEM_OTHER_ERROR,
            "Method calls require an instance of a class");
      return false;
    }
    lookupName = *receiverType->objType + "::" + n->call.name;
    FnSymbol *method = ctx->sym.fnFind(lookupName.c_str());
    if (method && method->node_ptr->fn_def.isStatic) {
      warn(n->loc, (warnc_t)SEM_OTHER_ERROR,
            "Static methods must be called with Class::method, the function called will be droped");
    }
    if (!n->call.resolvedName)
      n->call.resolvedName = strdup(lookupName.c_str());
  }
  return true;
}

bool Semantic::checkCallArguments(ASTNode *n, const ResolvedSig &sig,
                                  FnSymbol *f, int parameterOffset) {
  BuiltinFunction *builtin =
      n->call.receiver ? nullptr
                       : BuiltinRegistry::instance().lookup(n->call.name);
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
    panic(call->loc, SEM_ARG_TYPE_MISMATCH, call->call.name);
    return false;
  }
  return true;
}

bool Semantic::checkNonVariadicCallArguments(ASTNode *n,
                                             const ResolvedSig &sig,
                                             FnSymbol *f,
                                             int parameterOffset) {
  const int argc = countCallArguments(n->call.args);
  if (argc != (int)sig.paramCount) {
    panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
    return false;
  }

  BuiltinFunction *b =
      n->call.receiver ? nullptr
                       : BuiltinRegistry::instance().lookup(n->call.name);
  ASTNode *arg = n->call.args;
  for (int i = 0; i < sig.paramCount; ++i) {
    ASTNode *current = callArgument(arg);
    SA::Type *expected = nullptr;
    if (f && i + parameterOffset < f->paramCount) {
      expected = f->params[i + parameterOffset].type;
    } else if (b && i < (int)b->param_types.size()) {
      expected = b->param_types[i]->type;
    }

    if (!checkCallArgument(n, current, expected))
      return false;
    arg = nextCallArgument(arg);
  }
  return true;
}

bool Semantic::checkBuiltinVariadicCallArguments(ASTNode *n) {
  BuiltinFunction *builtin =
      BuiltinRegistry::instance().lookup(n->call.name);
  if (!builtin)
    return false;

  size_t fixedParamCount = 0;
  for (auto *param : builtin->param_types) {
    if (!param || param->type->base == UNKNOWN)
      break;
    ++fixedParamCount;
  }

  ASTNode *arg = n->call.args;
  for (size_t i = 0; i < fixedParamCount; ++i) {
    if (!checkCallArgument(n, callArgument(arg),
                           builtin->param_types[i]->type))
      return false;
    arg = nextCallArgument(arg);
  }

  SA::Type *variadicType = builtin->param_types.empty()
                               ? nullptr
                               : builtin->param_types.back()->type;
  while (arg) {
    if (!checkCallArgument(n, callArgument(arg), variadicType))
      return false;
    arg = nextCallArgument(arg);
  }
  return true;
}

bool Semantic::checkUserVariadicCallArguments(ASTNode *n, FnSymbol *f,
                                               int parameterOffset,
                                               size_t fixedParamCount) {
  std::vector<SA::Type *> variadicTypes;
  for (int i = fixedParamCount + parameterOffset; i < f->paramCount; ++i) {
    if (f->params[i].is_variadic) {
      SA::Type *inner = f->params[i].type ? f->params[i].type->inner : nullptr;
      variadicTypes.push_back(inner);
    }
  }

  const int argc = countCallArguments(n->call.args);
  if (argc < (int)fixedParamCount) {
    panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
    return false;
  }

  ASTNode *arg = n->call.args;
  for (size_t i = 0; i < fixedParamCount; ++i) {
    if (!checkCallArgument(n, callArgument(arg),
                           f->params[i + parameterOffset].type))
      return false;
    arg = nextCallArgument(arg);
  }

  size_t currentGroup = 0;
  std::vector<bool> groupHasArgument(variadicTypes.size(), false);
  while (arg) {
    ASTNode *currentArgument = callArgument(arg);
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
      panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
      return false;
    }
    if (group >= variadicTypes.size())
      group = variadicTypes.size() - 1;

    SA::Type *expected = variadicTypes[group];
    if (expected && expected->base == LIST) {
      if (!typesAreCompatible(actual, expected)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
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
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return false;
      }
    }

    groupHasArgument[group] = true;
    arg = nextCallArgument(arg);
    currentGroup = group;
  }

  if (variadicTypes.size() > 1) {
    if (!std::all_of(groupHasArgument.begin(), groupHasArgument.end(),
                     [](bool hasArgument) { return hasArgument; })) {
      panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
      return false;
    }
  }
  return true;
}

SA::Type *Semantic::call(ASTNode *n) {
  if (!n || !n->call.name)
    return nullptr;

  std::string lookupName;
  if (!resolveCallTarget(n, lookupName))
    return nullptr;

  // Special handling for built-in 'len' property
  if (!n->call.receiver && strcmp(n->call.name, "len") == 0) {
    SA::Type *argType = checkExpr(n->call.args);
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
  if (f && f->node_ptr && f->node_ptr->fn_def.owner) {
    const auto &method = f->node_ptr->fn_def;
    if (n->call.staticOwner && !method.isStatic) {
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("Instance method '%s' reqiures instance of object '%s'", n->call.name, n->call.staticOwner));
      return nullptr;
    }
    if (method.access != ACCESS_PUBLIC && currClass != method.owner) {
      panic(n->loc, SEM_OTHER_ERROR, "Method is not accessible here");
      return nullptr;
    }
  }
  const int parameterOffset =
      n->call.receiver && f && f->node_ptr && f->node_ptr->fn_def.owner &&
              !f->node_ptr->fn_def.isStatic
          ? 1 : 0;
  sig.paramCount -= parameterOffset;

  if (!sig.exists) {
    panic(n->loc, SEM_CALL_UNDEF_FN, n->call.name);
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