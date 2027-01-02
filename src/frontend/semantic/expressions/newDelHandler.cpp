#include "semantic/semantic.hpp"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

SA::Type *Semantic::checkDelete(ASTNode *n) {
  if (!n)
    return nullptr;
  const auto &deleteExpr = n->as<ASTDeleteExpr>();
  if (!deleteExpr.operand)
    return nullptr;

  SA::Type *operandType = checkExpr(deleteExpr.operand);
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
  if (deleteExpr.isStackPtrList) {
    if (!stackPtrList) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del[&] requires a stack list of pointers to heap objects");
      return nullptr;
    }
  } else {
    if (deleteExpr.isPointerArray &&
        (!deleteExpr.isArray || !pointerArray)) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del*[] requires an array of class pointers");
      return nullptr;
    }
    if (deleteExpr.isArray && pointerArray &&
        !deleteExpr.isPointerArray) {
      panic(n->loc, SEM_OTHER_ERROR,
            "Use del*[] to destroy an array of class pointers");
      return nullptr;
    }
  }

  SA::Type *destructorType = nullptr;
  if (deleteExpr.isStackPtrList) {
    destructorType = operandType->inner->inner;
  } else if (deleteExpr.isArray) {
    if (operandType->kind != SA::PRIMITIVE || operandType->base != PTR ||
        !operandType->isArrayPtr) {
      panic(n->loc, SEM_OTHER_ERROR,
            "del[] requires an array allocation");
      return nullptr;
    }
    if (deleteExpr.isPointerArray)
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

  if (deleteExpr.isArray && !deleteExpr.isPointerArray &&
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
          destructor->node_ptr->as<ASTFnDef>().otherInfo->isStatic) {
        panic(n->loc, SEM_OTHER_ERROR,
              "A class destructor must be an instance method");
        return nullptr;
      }

      const ASTNode *method = destructor->node_ptr;
      if (method->as<ASTFnDef>().otherInfo->access != ACCESS_PUBLIC && currClass != className) {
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

  n->type = SA::currentArena().make<SA::Type>(VOID, nullptr);
  return n->type;
}

SA::Type *Semantic::checkNew(ASTNode *n) {
  if (!n)
    return nullptr;
  const auto &newExpr = n->as<ASTNewExpr>();
  if (newExpr.className.empty())
    return nullptr;

  const std::string &className = newExpr.className;
  if (newExpr.isArray) {
    if (!newExpr.arraySize) {
      panic(n->loc, SEM_OTHER_ERROR, "Array allocation requires a size");
      return nullptr;
    }
    SA::Type *sizeType = checkExpr(newExpr.arraySize);
    if (!sizeType || sizeType->kind != SA::PRIMITIVE || !isNumeric(sizeType->base)) {
      panic(n->loc, SEM_OTHER_ERROR, "Array size must be an integer");
      return nullptr;
    }
  }
  if (ctx->sym.structExists(className) != SUCCESS) {
    panic(n->loc, SEM_VAR_UNDECL, className);
    return nullptr;
  }

  if (newExpr.isPointerArray) {
    auto *classType = SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(className), nullptr);
    auto *elementType = SA::currentArena().make<SA::Type>(PTR, classType);
    n->type = SA::currentArena().make<SA::Type>(PTR, elementType);
    n->type->isArrayPtr = true;
    n->type->ismut = newExpr.isMutable;
    return n->type;
  }

  const std::string constructorName = className + "::init";
  FnSymbol *constructor = ctx->sym.fnFind(constructorName.c_str());
  if (!constructor) {
    if (!newExpr.args.empty()) {
      panic(n->loc, SEM_CALL_UNDEF_FN, "init");
      return nullptr;
    }
  } else {
    if (!constructor->node_ptr || constructor->node_ptr->as<ASTFnDef>().otherInfo->isStatic) {
      panic(n->loc, SEM_OTHER_ERROR,
            "A class constructor must be an instance method");
      return nullptr;
    }
    const auto &method = constructor->node_ptr->as<ASTFnDef>();
    if (method.otherInfo->access != ACCESS_PUBLIC && currClass != className) {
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

    ASTNode *callNode = makeASTNode(AST_CALL);
    auto &call = callNode->as<ASTCall>();
    call.name = "init";
    call.args = newExpr.args;
    callNode->loc = n->loc;
    if (!checkCallArguments(callNode, sig, constructor, 1))
      return nullptr;
  }

  auto *classType =
      SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(className), nullptr);
  n->type = SA::currentArena().make<SA::Type>(PTR, classType);
  n->type->ismut = newExpr.isMutable;
  n->type->isArrayPtr = newExpr.isArray;
  return n->type;
}
