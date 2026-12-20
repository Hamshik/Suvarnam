#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "frontend/ast/ast.h"
#include "utils/error_handler/error.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

ASTNode *callArgument(ASTNode *args) {
  return args && args->kind == AST_SEQ ? args->seq.a : args;
}

ASTNode *nextCallArgument(ASTNode *args) {
  return args && args->kind == AST_SEQ ? args->seq.b : nullptr;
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
            "Static methods must be called with Class::method");
    }
    if (!n->call.resolvedName)
      n->call.resolvedName = strdup(lookupName.c_str());
  }
  return true;
}

bool Semantic::checkCallArguments(ASTNode *n, const ResolvedSig &sig,
                                  FnSymbol *f, int parameterOffset) {
  BuiltinFunction *b =
      n->call.receiver ? nullptr
                       : BuiltinRegistry::instance().lookup(n->call.name);
  const bool isVariadicBuiltin = [&] {
    if (!b)
      return false;
    for (auto *param : b->param_types) {
      if (param && param->type->base == UNKNOWN)
        return true;
    }
    return false;
  }();

  bool hasUserVariadicParam = false;
  size_t fixedUserParamCount = 0;
  if (f) {
    for (int i = parameterOffset; i < f->paramCount; ++i) {
      if (f->params[i].is_variadic) {
        hasUserVariadicParam = true;
        break;
      }
      ++fixedUserParamCount;
    }
  }

  if (isVariadicBuiltin)
    return checkBuiltinVariadicCallArguments(n);
  if (hasUserVariadicParam)
    return checkUserVariadicCallArguments(n, f, parameterOffset,
                                          fixedUserParamCount);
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
  int argc = 0;
  for (ASTNode *arg = n->call.args; arg; arg = nextCallArgument(arg))
    ++argc;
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

  int argc = 0;
  for (ASTNode *arg = n->call.args; arg; arg = nextCallArgument(arg))
    ++argc;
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
    for (bool hasArgument : groupHasArgument) {
      if (!hasArgument) {
        panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
        return false;
      }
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

SA::Type *Semantic::checkDelete(ASTNode *n) {
  if (!n || !n->deleteExpr.operand)
    return nullptr;

  SA::Type *operandType = checkExpr(n->deleteExpr.operand);
  if (!operandType)
    return nullptr;

  const bool pointerArray =
      operandType->kind == SA::PRIMITIVE && operandType->base == PTR &&
      operandType->inner && operandType->inner->kind == SA::PRIMITIVE &&
      operandType->inner->base == PTR && operandType->inner->inner &&
      operandType->inner->inner->kind == SA::USER_DEFINED;
  const bool stackPtrList =
      operandType->kind == SA::PRIMITIVE && operandType->base == LIST &&
      operandType->inner && operandType->inner->kind == SA::PRIMITIVE &&
      operandType->inner->base == PTR && operandType->inner->inner &&
      operandType->inner->inner->kind == SA::USER_DEFINED;
  if (n->deleteExpr.isStackPtrList) {
    if (!stackPtrList) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del[&] requires a stack list of pointers to heap objects");
      return nullptr;
    }
  } else {
    if (n->deleteExpr.isPointerArray &&
        (!n->deleteExpr.isArray || !pointerArray)) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del*[] requires an array of class pointers");
      return nullptr;
    }
    if (n->deleteExpr.isArray && pointerArray &&
        !n->deleteExpr.isPointerArray) {
      panic(n->loc, SEM_OTHER_ERROR,
            "Use del*[] to destroy an array of class pointers");
      return nullptr;
    }
  }

  SA::Type *destructorType = nullptr;
  if (n->deleteExpr.isStackPtrList) {
    destructorType = operandType->inner->inner;
  } else if (n->deleteExpr.isArray) {
    if (operandType->kind != SA::PRIMITIVE || operandType->base != PTR ||
        !operandType->isArrayPtr) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del[] requires an array allocation");
      return nullptr;
    }
    if (n->deleteExpr.isPointerArray)
      destructorType = operandType->inner->inner;
    else
      destructorType = operandType->inner;
  } else if (operandType->kind != SA::PRIMITIVE ||
             operandType->base != PTR) {
    panic(n->loc, SEM_OTHER_ERROR, "del requires a pointer value");
    return nullptr;
  } else if (operandType->isArrayPtr) {
    panic(n->loc, SEM_OTHER_ERROR,
          "Use del[] or del*[] to destroy an array allocation");
    return nullptr;
  } else {
    destructorType = operandType->inner;
  }

  if (n->deleteExpr.isArray && !n->deleteExpr.isPointerArray &&
      destructorType &&
      destructorType->kind == SA::PRIMITIVE &&
      destructorType->base == PTR)
    destructorType = destructorType->inner;

  if (destructorType && destructorType->kind == SA::USER_DEFINED &&
      destructorType->objType) {
    const std::string className = *destructorType->objType;
    const std::string destructorName = className + "::del";
    FnSymbol *destructor = ctx->sym.fnFind(destructorName.c_str());
    if (destructor) {
      if (!destructor->node_ptr ||
          destructor->node_ptr->kind != AST_FN ||
          destructor->node_ptr->fn_def.isStatic) {
        panic(n->loc, SEM_OTHER_ERROR,
              "A class destructor must be an instance method");
        return nullptr;
      }

      const ASTNode *method = destructor->node_ptr;
      if (method->fn_def.access != ACCESS_PUBLIC && currClass != className) {
        panic(n->loc, SEM_OTHER_ERROR,
              "Class destructor is not accessible here");
        return nullptr;
      }
      if (destructor->paramCount != 1) {
        panic(n->loc, SEM_OTHER_ERROR,
              "A class destructor cannot declare parameters");
        return nullptr;
      }
      if (!destructor->ret || destructor->ret->kind != SA::PRIMITIVE ||
          destructor->ret->base != VOID) {
        panic(n->loc, SEM_OTHER_ERROR,
              "A class destructor must return void");
        return nullptr;
      }
    }
  }

  n->type = new SA::Type(VOID, nullptr);
  return n->type;
}

SA::Type *Semantic::checkNew(ASTNode *n) {
  if (!n || !n->newExpr.className)
    return nullptr;

  const std::string className = n->newExpr.className;
  if (n->newExpr.isArray) {
    if (!n->newExpr.arraySize) {
      panic(n->loc, SEM_OTHER_ERROR, "Array allocation requires a size");
      return nullptr;
    }
    SA::Type *sizeType = checkExpr(n->newExpr.arraySize);
    if (!sizeType || sizeType->kind != SA::PRIMITIVE ||
        (sizeType->base != I8 && sizeType->base != I16 &&
         sizeType->base != I32 && sizeType->base != I64 &&
         sizeType->base != U8 && sizeType->base != U16 &&
         sizeType->base != U32 && sizeType->base != U64)) {
      panic(n->loc, SEM_OTHER_ERROR, "Array size must be an integer");
      return nullptr;
    }
  }
  if (ctx->sym.structExists(className) != SUCCESS) {
    panic(n->loc, SEM_VAR_UNDECL, className.c_str());
    return nullptr;
  }

  if (n->newExpr.isPointerArray) {
    auto *classType = new SA::Type(new std::string(className), nullptr);
    auto *elementType = new SA::Type(PTR, classType);
    n->type = new SA::Type(PTR, elementType);
    n->type->isArrayPtr = true;
    n->type->ismut = n->newExpr.isMutable;
    return n->type;
  }

  const std::string constructorName = className + "::init";
  FnSymbol *constructor = ctx->sym.fnFind(constructorName.c_str());
  const bool aggregateInitialization =
      n->newExpr.isAggregate || (!constructor && !n->newExpr.args);
  if (aggregateInitialization) {
    ASTNode initializer{};
    initializer.kind = AST_CLASS_INIT;
    initializer.classInit.name = n->newExpr.className;
    initializer.classInit.fields = n->newExpr.fields;
    initializer.loc = n->loc;
    SA::Type *expected = nullptr;
    if (!checkStructInit(&initializer, expected))
      return nullptr;
    n->newExpr.isAggregate = true;
  } else if (!constructor) {
    if (n->newExpr.args) {
      panic(n->loc, SEM_CALL_UNDEF_FN, "init");
      return nullptr;
    }
  } else {
    if (!constructor->node_ptr || constructor->node_ptr->fn_def.isStatic) {
      panic(n->loc, SEM_OTHER_ERROR,
            "A class constructor must be an instance method");
      return nullptr;
    }
    const auto &method = constructor->node_ptr->fn_def;
    if (method.access != ACCESS_PUBLIC && currClass != className) {
      panic(n->loc, SEM_OTHER_ERROR, "Constructor is not accessible here");
      return nullptr;
    }

    ResolvedSig sig = getCallSig(constructorName.c_str());
    if (!sig.exists || sig.paramCount == 0) {
      panic(n->loc, INTERNAL_ERROR,
            "Constructor signature is missing its instance parameter");
      return nullptr;
    }
    --sig.paramCount;

    ASTNode callNode{};
    callNode.kind = AST_CALL;
    callNode.call.name = const_cast<char *>("init");
    callNode.call.args = n->newExpr.args;
    callNode.loc = n->loc;
    if (!checkCallArguments(&callNode, sig, constructor, 1))
      return nullptr;
  }

  auto *classType =
      new SA::Type(new std::string(className), nullptr);
  n->type = new SA::Type(PTR, classType);
  n->type->ismut = n->newExpr.isMutable;
  n->type->isArrayPtr = n->newExpr.isArray;
  return n->type;
}
