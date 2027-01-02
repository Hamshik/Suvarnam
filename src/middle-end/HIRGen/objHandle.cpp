#include "shared/HIRNode.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "HIRGen/HIRGen.hpp"
#include "utils/error_handler/error.h"
#include <cstring>
#include <string>

ASTNode *HIRGenerator::resolveStructInitValue(
    ASTNode *initializer, const Fields &declaration, size_t index,
    const std::vector<ASTNode *> &entries, bool named) {
  ASTNode *value = nullptr;
  if (named) {
    for (ASTNode *entry : entries) {
      if (entry && entry->kind == AST_FIELD) {
        const auto &field = entry->as<ASTField>();
        if (field.name == declaration.name) {
          value = field.defaultField;
          break;
        }
      }
    }
  } else if (index < entries.size()) {
    value = entries[index];
  }

  if (!value && declaration.nodePtrKind == Fields::NodePtrKind::AST)
    value = declaration.nodePtr.astNode;
  if (!value) {
    panic(initializer->loc, INTERNAL_ERROR,
          "Struct initializer is missing a required field");
    return nullptr;
  }
  return value;
}

Fields *HIRGenerator::emitStructInitField(const Fields &declaration,
                                          ASTNode *value, size_t index) {
  HIRNode *loweredValue = generate(value);
  if (!loweredValue)
    return nullptr;

  auto *field = new Fields;
  field->nodePtrKind = Fields::NodePtrKind::HIR;
  field->nodePtr.hirNode = loweredValue;
  field->name = declaration.name;
  field->index = index;
  field->isMut = declaration.isMut;
  field->type = declaration.type;
  return field;
}

HIRNode *HIRGenerator::emitStructInit(ASTNode *node) {
  if (!node)
    return nullptr;
  const auto &classInit = node->as<ASTClassInit>();
  if (classInit.name.empty()) {
    panic(node->loc, INTERNAL_ERROR, "Struct initializer has no name");
    return nullptr;
  }

  const std::string &structName = classInit.name;
  const size_t fieldCount = ctx->sym.structFieldCount(structName);
  const std::vector<ASTNode *> &entries = classInit.fields;

  const bool named = !entries.empty() && entries.front() &&
                     entries.front()->kind == AST_FIELD;
  auto *result = makeHIRNode(ctx->arena, ASTKind::AST_CLASS_INIT);
  auto &init = result->as<HIRClassInit>();
  init.name = structName;
  init.fields = new std::vector<Fields *>();
  result->type = node->type;
  result->loc = node->loc;

  for (size_t index = 0; index < fieldCount; ++index) {
    const Fields *declaration = ctx->sym.structFieldAt(structName, index);
    if (!declaration || declaration->name.empty() ||
        declaration->nodePtrKind != Fields::NodePtrKind::AST) {
      panic(node->loc, INTERNAL_ERROR,
            "Struct definition has an invalid field");
      return nullptr;
    }

    ASTNode *value =
        resolveStructInitValue(node, *declaration, index, entries, named);
    if (!value) {
      return nullptr;
    }

    Fields *field = emitStructInitField(*declaration, value, index);
    if (!field)
      return nullptr;
    init.fields->push_back(field);
  }

  return result;
}

HIRNode *HIRGenerator::emitDelete(ASTNode *node) {
  if (!node)
    return nullptr;
  const auto &deleteExpr = node->as<ASTDeleteExpr>();
  if (!deleteExpr.operand)
    return nullptr;

  HIRNode *operand = generate(deleteExpr.operand);
  if (!operand)
    return nullptr;

  const std::string temporary =
      "\003delete.instance." + std::to_string(temVarCounter++);
  auto *block = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
  auto *blockStmts = new std::vector<HIRNode *>();
  block->as<HIRBlock>().stmts = blockStmts;
  block->type = ctx->arena.make<SA::Type>(VOID, nullptr);
  block->loc = node->loc;

  auto makeTemporary = [&]() {
    auto *variable = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
    variable->as<std::string>() = temporary;
    variable->type = operand->type;
    variable->loc = node->loc;
    return variable;
  };
  HIRNode *saveOperand =
      createAssign(makeTemporary(), operand, OP_ASSIGN, true);
  saveOperand->type = operand->type;
  saveOperand->loc = node->loc;
  blockStmts->push_back(saveOperand);

  if (deleteExpr.isStackPtrList) {
    SA::Type *classType =
        (operand->type && operand->type->inner) ? operand->type->inner->inner
                                                : nullptr;
    const std::string destructorName =
        classType && classType->kind == SA::USER_DEFINED && classType->objType
            ? *classType->objType + "::del"
            : std::string();
    const bool hasDestructor = !destructorName.empty() &&
                               ctx->sym.fnFind(destructorName.c_str());
    HIRNode *destroyer = makeHIRNode(ctx->arena, ASTKind::AST_NULL);
    destroyer->type = ctx->arena.make<SA::Type>(PTR, nullptr);
    destroyer->loc = node->loc;
    if (hasDestructor) {
      destroyer = makeHIRNode(ctx->arena, ASTKind::AST_FUNCTION_REF);
      destroyer->as<std::string>() = destructorName;
      destroyer->type = ctx->arena.make<SA::Type>(PTR, nullptr);
      destroyer->loc = node->loc;
    }
    auto *args = new std::vector<HIRNode *>{makeTemporary(), destroyer};
    HIRNode *freeList =
        createCall("_SA_free_ptr_list", args, ctx->arena.make<SA::Type>(VOID, nullptr));
    freeList->loc = node->loc;
    blockStmts->push_back(freeList);
    return block;
  }

  if (deleteExpr.isArray) {
    if (operand->type && operand->type->kind == SA::PRIMITIVE &&
        operand->type->base == PTR) {
      auto *lengthArgs = new std::vector<HIRNode *>{makeTemporary()};
      HIRNode *length = createCall("_SA_array_length", lengthArgs,
                                   ctx->arena.make<SA::Type>(U64, nullptr));
      SA::Type *elementType = operand->type->inner;
      SA::Type *classType = elementType;
      const bool pointerArray = deleteExpr.isPointerArray;
      if (pointerArray)
        classType = elementType->inner;

      const std::string destructorName =
          classType && classType->kind == SA::USER_DEFINED && classType->objType
              ? *classType->objType + "::del"
              : std::string();
      const bool hasDestructor = !destructorName.empty() &&
                                 ctx->sym.fnFind(destructorName.c_str());

      if (pointerArray || (elementType &&
                           elementType->kind == SA::USER_DEFINED)) {
        HIRNode *destroyer = makeHIRNode(ctx->arena, ASTKind::AST_NULL);
        destroyer->type = ctx->arena.make<SA::Type>(PTR, nullptr);
        destroyer->loc = node->loc;
        if (hasDestructor) {
          destroyer = makeHIRNode(ctx->arena, ASTKind::AST_FUNCTION_REF);
          destroyer->as<std::string>() = destructorName;
          destroyer->type = ctx->arena.make<SA::Type>(PTR, nullptr);
          destroyer->loc = node->loc;
        }

        auto *args = new std::vector<HIRNode *>{makeTemporary(), length};
        const char *freeFunction =
            pointerArray ? "_SA_free_ptr_array" : "_SA_free_obj_array";
        if (!pointerArray) {
          auto *size = makeHIRNode(ctx->arena, ASTKind::AST_SIZEOF);
          size->type = elementType;
          size->loc = node->loc;
          args->push_back(size);
        }
        args->push_back(destroyer);
        HIRNode *freeArray =
            createCall(freeFunction, args, ctx->arena.make<SA::Type>(VOID, nullptr));
        freeArray->loc = node->loc;
        blockStmts->push_back(freeArray);
      } else {
        auto *freeArgs = new std::vector<HIRNode *>{makeTemporary()};
        HIRNode *freeArray =
            createCall("_SA_array_free", freeArgs, ctx->arena.make<SA::Type>(VOID, nullptr));
        freeArray->loc = node->loc;
        blockStmts->push_back(freeArray);
      }
    } else {
      HIRNode *length = nullptr;
      if (operand->type && operand->type->kind == SA::PRIMITIVE &&
          operand->type->base == LIST) {
        auto *lengthArgs = new std::vector<HIRNode *>{makeTemporary()};
        length = createCall("len", lengthArgs, ctx->arena.make<SA::Type>(I64, nullptr));
      } else {
        length = createLiteral((SA::Value){.u64 = 0},
                               ctx->arena.make<SA::Type>(U64, nullptr), ASTKind::AST_NUM);
      }
      auto *args = new std::vector<HIRNode *>{makeTemporary(), length};
      HIRNode *freeList =
          createCall("_SA_free_ls", args, ctx->arena.make<SA::Type>(VOID, nullptr));
      freeList->loc = node->loc;
      blockStmts->push_back(freeList);
    }
    return block;
  }

  HIRNode *destructor = nullptr;
  if (operand->type && operand->type->kind == SA::PRIMITIVE &&
      operand->type->base == PTR && operand->type->inner &&
      operand->type->inner->kind == SA::USER_DEFINED &&
      operand->type->inner->objType) {
    const std::string destructorName =
        *operand->type->inner->objType + "::del";
    if (ctx->sym.fnFind(destructorName.c_str())) {
      auto *destructorArgs = new std::vector<HIRNode *>{makeTemporary()};
      destructor = createCall(
          destructorName.c_str(), destructorArgs, ctx->arena.make<SA::Type>(VOID, nullptr));
      destructor->loc = node->loc;
    }
  }

  auto *freeArgs = new std::vector<HIRNode *>{makeTemporary()};
  HIRNode *freeCall =
      createCall("_SA_free", freeArgs, ctx->arena.make<SA::Type>(VOID, nullptr));
  freeCall->loc = node->loc;
  if (destructor) {
    auto *condition = createBinOp(
        OP_NEQ, makeTemporary(),
        makeHIRNode(ctx->arena, ASTKind::AST_NULL), ctx->arena.make<SA::Type>(BOOL, nullptr));
    condition->as<HIRBinary>().right->type = operand->type;
    condition->loc = node->loc;

    auto *thenBlock = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
    thenBlock->as<HIRBlock>().stmts = new std::vector<HIRNode *>{destructor, freeCall};
    thenBlock->loc = node->loc;

    auto *guard = makeHIRNode(ctx->arena, ASTKind::AST_IF);
    auto &guardIf = guard->as<HIRIf>();
    guardIf.cond = condition;
    guardIf.thenBranch = thenBlock;
    guardIf.elseBranch = nullptr;
    guard->type = ctx->arena.make<SA::Type>(VOID, nullptr);
    guard->loc = node->loc;
    blockStmts->push_back(guard);
  } else {
    blockStmts->push_back(freeCall);
  }
  return block;
}

HIRNode *HIRGenerator::emitNew(ASTNode *node) {
  if (!node || !node->type ||
      node->type->kind != SA::PRIMITIVE || node->type->base != PTR ||
      !node->type->inner)
    return nullptr;
  const auto &newExpr = node->as<ASTNewExpr>();
  if (newExpr.className.empty())
    return nullptr;

  SA::Type *classType = node->type->inner;
  if (newExpr.isPointerArray && classType->kind == SA::PRIMITIVE &&
      classType->base == PTR)
    classType = classType->inner;
  if (!classType || classType->kind != SA::USER_DEFINED ||
      !classType->objType)
    return nullptr;

  const std::string &className = newExpr.className;
  const std::string temporary =
      "\003new.instance." + std::to_string(temVarCounter++);
  auto *block = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
  auto *blockStmts = new std::vector<HIRNode *>();
  block->as<HIRBlock>().stmts = blockStmts;
  block->type = node->type;
  block->loc = node->loc;

  // Lower allocation to an ordinary runtime call. AST_SIZEOF is resolved by
  // LLVM codegen using the module's DataLayout, so padding and alignment are
  // included in the byte count.
  auto *size = makeHIRNode(ctx->arena, ASTKind::AST_SIZEOF);
  size->type = node->type->inner;
  size->loc = node->loc;
  auto *mallocArgs = new std::vector<HIRNode *>();
  const char *allocator = "_SA_malloc";
  if (newExpr.isArray) {
    HIRNode *count = generate(newExpr.arraySize);
    if (!count)
      return nullptr;
    allocator = "_SA_array_malloc";
    mallocArgs->push_back(size);
    mallocArgs->push_back(count);
  } else {
    mallocArgs->push_back(size);
  }
  HIRNode *allocation = createCall(allocator, mallocArgs, node->type);
  allocation->loc = node->loc;

  auto *target = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
  target->as<std::string>() = temporary;
  target->type = node->type;
  target->loc = node->loc;
  HIRNode *saveAllocation = createAssign(target, allocation, OP_ASSIGN, true);
  saveAllocation->type = node->type;
  saveAllocation->loc = node->loc;
  blockStmts->push_back(saveAllocation);

  const std::string constructorName = className + "::init";
  if (newExpr.isArray && !newExpr.isPointerArray) {
    auto *initArgs = new std::vector<HIRNode *>();
    auto *array = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
    array->as<std::string>() = temporary;
    array->type = node->type;
    array->loc = node->loc;
    initArgs->push_back(array);
    initArgs->push_back(generate(newExpr.arraySize));
    HIRNode *initialize = createCall("init_all_elems", initArgs,
                                     ctx->arena.make<SA::Type>(VOID, nullptr));
    initialize->loc = node->loc;
    auto &initCall = initialize->as<HIRCall>();
    initCall.initElementType = node->type->inner;
    if (newExpr.isAggregate) {
      ASTNode *initializer = makeASTNode(AST_CLASS_INIT);
      auto &ci = initializer->as<ASTClassInit>();
      ci.name = newExpr.className;
      ci.fields = newExpr.fields;
      initializer->type = node->type->inner;
      initializer->loc = node->loc;
      HIRNode *aggregate = emitStructInit(initializer);
      if (!aggregate)
        return nullptr;
      initArgs->push_back(aggregate);
      initCall.initAggregate = true;
    } else if (ctx->sym.fnFind(constructorName.c_str())) {
      initCall.initFunction = constructorName;
      {
        for (ASTNode *current : newExpr.args) {
          HIRNode *lowered = generate(current);
          if (!lowered)
            return nullptr;
          initArgs->push_back(lowered);
        }
      }
    }
    blockStmts->push_back(initialize);
  } else if (!newExpr.isPointerArray){
    if (newExpr.isAggregate) {
      ASTNode *initializer = makeASTNode(AST_CLASS_INIT);
      auto &ci = initializer->as<ASTClassInit>();
      ci.name = newExpr.className;
      ci.fields = newExpr.fields;
      initializer->type = node->type->inner;
      initializer->loc = node->loc;
      HIRNode *aggregate = emitStructInit(initializer);
      if (!aggregate)
        return nullptr;

      auto *receiver = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
      receiver->as<std::string>() = temporary;
      receiver->type = node->type;
      receiver->loc = node->loc;
      auto *deref = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
      auto &derefBin = deref->as<HIRBinary>();
      derefBin.op = OP_DEREF;
      derefBin.left = receiver;
      deref->type = node->type->inner;
      deref->loc = node->loc;
      HIRNode *initialize = createAssign(deref, aggregate, OP_ASSIGN, false);
      initialize->type = node->type->inner;
      initialize->loc = node->loc;
      blockStmts->push_back(initialize);
    } else if (ctx->sym.fnFind(constructorName.c_str())) {
      auto *receiver = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
      receiver->as<std::string>() = temporary;
      receiver->type = node->type;
      receiver->loc = node->loc;

      auto *args = new std::vector<HIRNode *>();
      args->push_back(receiver);
      {
        for (ASTNode *current : newExpr.args) {
          HIRNode *lowered = generate(current);
          if (!lowered)
            return nullptr;
          args->push_back(lowered);
        }
      }
      HIRNode *constructor =
          createCall(constructorName.c_str(), args, ctx->arena.make<SA::Type>(VOID, nullptr));
      constructor->loc = node->loc;
      blockStmts->push_back(constructor);
    }
  }
  auto *result = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
  result->as<std::string>() = temporary;
  result->type = node->type;
  result->loc = node->loc;
  blockStmts->push_back(result);
  return block;
}

HIRNode *HIRGenerator::emitClassDecl(ASTNode *node) {
  const auto &classDecl = node->as<ASTClassDecl>();
  HIRNode *declaration = makeHIRNode(ctx->arena, ASTKind::AST_CLASS);
  auto &structDec = declaration->as<HIRStructDec>();
  structDec.name = classDecl.name;
  structDec.fields = new std::vector<Fields *>();
  declaration->type = node->type;
  declaration->loc = node->loc;
  const size_t fieldCount = ctx->sym.structFieldCount(classDecl.name);
  for (size_t index = 0; index < fieldCount; ++index) {
    const Fields *fieldNode =
        ctx->sym.structFieldAt(classDecl.name, index);
    if (!fieldNode || !fieldNode->type)
      continue;
    auto *field = new Fields;
    field->nodePtrKind = Fields::NodePtrKind::HIR;
    field->nodePtr.hirNode =
        generate(fieldNode->nodePtrKind == Fields::NodePtrKind::AST
                     ? fieldNode->nodePtr.astNode
                     : nullptr);
    field->name = fieldNode->name;
    field->index = fieldNode->index;
    field->isMut = fieldNode->isMut;
    field->type = fieldNode->type;
    structDec.fields->push_back(field);
  }

  auto *classBody = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
  auto *bodyStmts = new std::vector<HIRNode *>();
  classBody->as<HIRBlock>().stmts = bodyStmts;
  bodyStmts->push_back(declaration);
  {
    for (ASTNode *fieldNode : classDecl.staticFields) {
      if (!fieldNode || fieldNode->kind != AST_FIELD)
        continue;
      const auto &field = fieldNode->as<ASTField>();
      if (field.name.empty())
        continue;

      auto *target = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
      target->as<std::string>() = classDecl.name + "::" + field.name;
      target->type = fieldNode->type;
      target->isglobal = true;
      auto *init = makeHIRNode(ctx->arena, ASTKind::AST_ASSIGN);
      auto &initAssign = init->as<HIRAssign>();
      initAssign.target = target;
      initAssign.value = field.defaultField
                               ? generate(field.defaultField)
                               : nullptr;
      initAssign.isDec = true;
      init->type = fieldNode->type;
      init->isglobal = true;
      init->isMutable = fieldNode->ismut;
      init->hasMutableInfo = true;
      bodyStmts->push_back(init);
    }
  }
  lowerStatements(&classDecl.methods, bodyStmts);
  classBody->loc = node->loc;
  return classBody;
}

HIRNode *HIRGenerator::emitStructMember(ASTNode *node) {
  if (!node)
    return nullptr;
  const auto &srcMember = node->as<ASTMember>();
  if (!srcMember.target || srcMember.name.empty())
    return nullptr;

  if (srcMember.is_static) {
    auto *variable = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
    variable->as<std::string>() =
        srcMember.target->as<std::string>() + "::" + srcMember.name;
    variable->type = node->type;
    variable->isglobal = true;
    variable->isMutable = srcMember.is_mutable;
    variable->hasMutableInfo = true;
    variable->loc = node->loc;
    return variable;
  }

  auto *member = makeHIRNode(ctx->arena, ASTKind::AST_MEMBER);
  auto &memberAccess = member->as<HIRMemberAccess>();
  memberAccess.target = generate(srcMember.target);
  if (memberAccess.target &&
      (memberAccess.target->kind == AST_PTR_INDEX ||
       memberAccess.target->kind == AST_PTR_SLOT_INDEX)) {
    auto *dereference = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
    auto &derefBin = dereference->as<HIRBinary>();
    derefBin.op = OP_DEREF;
    derefBin.left = memberAccess.target;
    dereference->type = srcMember.target->type;
    dereference->loc = srcMember.target->loc;
    memberAccess.target = dereference;
  }
  if (!currSelfClass.empty() && srcMember.target->kind == AST_VAR &&
      srcMember.target->as<std::string>() == "self") {
    auto *dereference = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
    auto &derefBin = dereference->as<HIRBinary>();
    derefBin.op = OP_DEREF;
    derefBin.left = memberAccess.target;
    dereference->type = srcMember.target->type;
    dereference->loc = srcMember.target->loc;
    memberAccess.target = dereference;
  }
  memberAccess.index = srcMember.index;
  memberAccess.name = srcMember.name;
  member->type = node->type;
  member->loc = node->loc;
  member->isglobal = node->isglobal;
  return member;
}
