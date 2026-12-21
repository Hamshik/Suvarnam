#include "semantic/semantic.hpp"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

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
