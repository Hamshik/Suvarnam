#include "shared/HIRNode.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "HIRGen/HIRGen.hpp"
#include "utils/error_handler/error.h"
#include <cstring>
#include <string>

std::vector<ASTNode *>
HIRGenerator::collectStructInitEntries(ASTNode *fields) const {
  std::vector<ASTNode *> entries;
  for (ASTNode *entry = fields; entry;) {
    if (entry->kind == AST_SEQ) {
      entries.push_back(entry->seq.a);
      entry = entry->seq.b;
    } else {
      entries.push_back(entry);
      break;
    }
  }
  return entries;
}

ASTNode *HIRGenerator::resolveStructInitValue(
    ASTNode *initializer, const Fields &declaration, size_t index,
    const std::vector<ASTNode *> &entries, bool named) {
  ASTNode *value = nullptr;
  if (named) {
    for (ASTNode *entry : entries) {
      if (entry && entry->kind == AST_FIELD && entry->field.name &&
          *entry->field.name == declaration.name) {
        value = entry->field.defaultField;
        break;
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
  if (!node || !node->classInit.name) {
    if (node)
      panic(node->loc, INTERNAL_ERROR, "Struct initializer has no name");
    return nullptr;
  }

  const std::string structName = node->classInit.name;
  const size_t fieldCount = ctx->sym.structFieldCount(structName);
  const std::vector<ASTNode *> entries =
      collectStructInitEntries(node->classInit.fields);

  const bool named = !entries.empty() && entries.front() &&
                     entries.front()->kind == AST_FIELD;
  auto *result = new HIRNode(ASTKind::AST_CLASS_INIT);
  result->classInit.name = strdup(node->classInit.name);
  result->classInit.fields = new std::vector<Fields *>();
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
    result->classInit.fields->push_back(field);
  }

  return result;
}

HIRNode *HIRGenerator::emitDelete(ASTNode *node) {
  if (!node || !node->deleteExpr.operand)
    return nullptr;

  HIRNode *operand = generate(node->deleteExpr.operand);
  if (!operand)
    return nullptr;

  const std::string temporary =
      "\003delete.instance." + std::to_string(temVarCounter++);
  auto *block = new HIRNode(ASTKind::AST_BLOCK);
  block->blockStmts = new std::vector<HIRNode *>();
  block->type = new SA::Type(VOID, nullptr);
  block->loc = node->loc;

  auto makeTemporary = [&]() {
    auto *variable = new HIRNode(ASTKind::AST_VAR);
    variable->name = strdup(temporary.c_str());
    variable->type = operand->type;
    variable->loc = node->loc;
    return variable;
  };
  HIRNode *saveOperand =
      createAssign(makeTemporary(), operand, OP_ASSIGN, true);
  saveOperand->type = operand->type;
  saveOperand->loc = node->loc;
  block->blockStmts->push_back(saveOperand);

  if (node->deleteExpr.isStackPtrList) {
    SA::Type *classType =
        (operand->type && operand->type->inner) ? operand->type->inner->inner
                                                : nullptr;
    const std::string destructorName =
        classType && classType->kind == SA::USER_DEFINED && classType->objType
            ? *classType->objType + "::del"
            : std::string();
    const bool hasDestructor = !destructorName.empty() &&
                               ctx->sym.fnFind(destructorName.c_str());
    HIRNode *destroyer = new HIRNode(ASTKind::AST_NULL);
    destroyer->type = new SA::Type(PTR, nullptr);
    destroyer->loc = node->loc;
    if (hasDestructor) {
      destroyer = new HIRNode(ASTKind::AST_FUNCTION_REF);
      destroyer->name = strdup(destructorName.c_str());
      destroyer->type = new SA::Type(PTR, nullptr);
      destroyer->loc = node->loc;
    }
    auto *args = new std::vector<HIRNode *>{makeTemporary(), destroyer};
    HIRNode *freeList =
        createCall("_SA_free_ptr_list", args, new SA::Type(VOID, nullptr));
    freeList->loc = node->loc;
    block->blockStmts->push_back(freeList);
    return block;
  }

  if (node->deleteExpr.isArray) {
    if (operand->type && operand->type->kind == SA::PRIMITIVE &&
        operand->type->base == PTR) {
      auto *lengthArgs = new std::vector<HIRNode *>{makeTemporary()};
      HIRNode *length = createCall("_SA_array_length", lengthArgs,
                                   new SA::Type(U64, nullptr));
      SA::Type *elementType = operand->type->inner;
      SA::Type *classType = elementType;
      const bool pointerArray = node->deleteExpr.isPointerArray;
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
        HIRNode *destroyer = new HIRNode(ASTKind::AST_NULL);
        destroyer->type = new SA::Type(PTR, nullptr);
        destroyer->loc = node->loc;
        if (hasDestructor) {
          destroyer = new HIRNode(ASTKind::AST_FUNCTION_REF);
          destroyer->name = strdup(destructorName.c_str());
          destroyer->type = new SA::Type(PTR, nullptr);
          destroyer->loc = node->loc;
        }

        auto *args = new std::vector<HIRNode *>{makeTemporary(), length};
        const char *freeFunction =
            pointerArray ? "_SA_free_ptr_array" : "_SA_free_obj_array";
        if (!pointerArray) {
          auto *size = new HIRNode(ASTKind::AST_SIZEOF);
          size->type = elementType;
          size->loc = node->loc;
          args->push_back(size);
        }
        args->push_back(destroyer);
        HIRNode *freeArray =
            createCall(freeFunction, args, new SA::Type(VOID, nullptr));
        freeArray->loc = node->loc;
        block->blockStmts->push_back(freeArray);
      } else {
        auto *freeArgs = new std::vector<HIRNode *>{makeTemporary()};
        HIRNode *freeArray =
            createCall("_SA_array_free", freeArgs, new SA::Type(VOID, nullptr));
        freeArray->loc = node->loc;
        block->blockStmts->push_back(freeArray);
      }
    } else {
      HIRNode *length = nullptr;
      if (operand->type && operand->type->kind == SA::PRIMITIVE &&
          operand->type->base == LIST) {
        auto *lengthArgs = new std::vector<HIRNode *>{makeTemporary()};
        length = createCall("len", lengthArgs, new SA::Type(I64, nullptr));
      } else {
        length = createLiteral((SA::Value){.u64 = 0},
                               new SA::Type(U64, nullptr), ASTKind::AST_NUM);
      }
      auto *args = new std::vector<HIRNode *>{makeTemporary(), length};
      HIRNode *freeList =
          createCall("_SA_free_ls", args, new SA::Type(VOID, nullptr));
      freeList->loc = node->loc;
      block->blockStmts->push_back(freeList);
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
          destructorName.c_str(), destructorArgs, new SA::Type(VOID, nullptr));
      destructor->loc = node->loc;
    }
  }

  auto *freeArgs = new std::vector<HIRNode *>{makeTemporary()};
  HIRNode *freeCall =
      createCall("_SA_free", freeArgs, new SA::Type(VOID, nullptr));
  freeCall->loc = node->loc;
  if (destructor) {
    auto *condition = createBinOp(
        OP_NEQ, makeTemporary(),
        new HIRNode(ASTKind::AST_NULL), new SA::Type(BOOL, nullptr));
    condition->binary.right->type = operand->type;
    condition->loc = node->loc;

    auto *thenBlock = new HIRNode(ASTKind::AST_BLOCK);
    thenBlock->blockStmts = new std::vector<HIRNode *>{destructor, freeCall};
    thenBlock->loc = node->loc;

    auto *guard = new HIRNode(ASTKind::AST_IF);
    guard->ifStmt.cond = condition;
    guard->ifStmt.thenBranch = thenBlock;
    guard->ifStmt.elseBranch = nullptr;
    guard->type = new SA::Type(VOID, nullptr);
    guard->loc = node->loc;
    block->blockStmts->push_back(guard);
  } else {
    block->blockStmts->push_back(freeCall);
  }
  return block;
}

HIRNode *HIRGenerator::emitNew(ASTNode *node) {
  if (!node || !node->newExpr.className || !node->type ||
      node->type->kind != SA::PRIMITIVE || node->type->base != PTR ||
      !node->type->inner)
    return nullptr;

  SA::Type *classType = node->type->inner;
  if (node->newExpr.isPointerArray && classType->kind == SA::PRIMITIVE &&
      classType->base == PTR)
    classType = classType->inner;
  if (!classType || classType->kind != SA::USER_DEFINED ||
      !classType->objType)
    return nullptr;

  const std::string className = node->newExpr.className;
  const std::string temporary =
      "\003new.instance." + std::to_string(temVarCounter++);
  auto *block = new HIRNode(ASTKind::AST_BLOCK);
  block->blockStmts = new std::vector<HIRNode *>();
  block->type = node->type;
  block->loc = node->loc;

  // Lower allocation to an ordinary runtime call. AST_SIZEOF is resolved by
  // LLVM codegen using the module's DataLayout, so padding and alignment are
  // included in the byte count.
  auto *size = new HIRNode(ASTKind::AST_SIZEOF);
  size->type = node->type->inner;
  size->loc = node->loc;
  auto *mallocArgs = new std::vector<HIRNode *>();
  const char *allocator = "_SA_malloc";
  if (node->newExpr.isArray) {
    HIRNode *count = generate(node->newExpr.arraySize);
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

  auto *target = new HIRNode(ASTKind::AST_VAR);
  target->name = strdup(temporary.c_str());
  target->type = node->type;
  target->loc = node->loc;
  HIRNode *saveAllocation = createAssign(target, allocation, OP_ASSIGN, true);
  saveAllocation->type = node->type;
  saveAllocation->loc = node->loc;
  block->blockStmts->push_back(saveAllocation);

  const std::string constructorName = className + "::init";
  if (node->newExpr.isArray && !node->newExpr.isPointerArray) {
    auto *initArgs = new std::vector<HIRNode *>();
    auto *array = new HIRNode(ASTKind::AST_VAR);
    array->name = strdup(temporary.c_str());
    array->type = node->type;
    array->loc = node->loc;
    initArgs->push_back(array);
    initArgs->push_back(generate(node->newExpr.arraySize));
    HIRNode *initialize = createCall("init_all_elems", initArgs,
                                     new SA::Type(VOID, nullptr));
    initialize->loc = node->loc;
    initialize->call.initElementType = node->type->inner;
    if (node->newExpr.isAggregate) {
      ASTNode initializer{};
      initializer.kind = AST_CLASS_INIT;
      initializer.classInit.name = node->newExpr.className;
      initializer.classInit.fields = node->newExpr.fields;
      initializer.type = node->type->inner;
      initializer.loc = node->loc;
      HIRNode *aggregate = emitStructInit(&initializer);
      if (!aggregate)
        return nullptr;
      initArgs->push_back(aggregate);
      initialize->call.initAggregate = true;
    } else if (ctx->sym.fnFind(constructorName.c_str())) {
      initialize->call.initFunction = strdup(constructorName.c_str());
      for (ASTNode *arg = node->newExpr.args; arg;) {
        ASTNode *current = arg->kind == AST_SEQ ? arg->seq.a : arg;
        HIRNode *lowered = generate(current);
        if (!lowered)
          return nullptr;
        initArgs->push_back(lowered);
        arg = arg->kind == AST_SEQ ? arg->seq.b : nullptr;
      }
    }
    block->blockStmts->push_back(initialize);
  } else if (!node->newExpr.isPointerArray){
    if (node->newExpr.isAggregate) {
      ASTNode initializer{};
      initializer.kind = AST_CLASS_INIT;
      initializer.classInit.name = node->newExpr.className;
      initializer.classInit.fields = node->newExpr.fields;
      initializer.type = node->type->inner;
      initializer.loc = node->loc;
      HIRNode *aggregate = emitStructInit(&initializer);
      if (!aggregate)
        return nullptr;

      auto *receiver = new HIRNode(ASTKind::AST_VAR);
      receiver->name = strdup(temporary.c_str());
      receiver->type = node->type;
      receiver->loc = node->loc;
      auto *deref = new HIRNode(ASTKind::AST_UNOP);
      deref->binary.op = OP_DEREF;
      deref->binary.left = receiver;
      deref->type = node->type->inner;
      deref->loc = node->loc;
      HIRNode *initialize = createAssign(deref, aggregate, OP_ASSIGN, false);
      initialize->type = node->type->inner;
      initialize->loc = node->loc;
      block->blockStmts->push_back(initialize);
    } else if (ctx->sym.fnFind(constructorName.c_str())) {
      auto *receiver = new HIRNode(ASTKind::AST_VAR);
      receiver->name = strdup(temporary.c_str());
      receiver->type = node->type;
      receiver->loc = node->loc;

      auto *args = new std::vector<HIRNode *>();
      args->push_back(receiver);
      for (ASTNode *arg = node->newExpr.args; arg;) {
        ASTNode *current = arg->kind == AST_SEQ ? arg->seq.a : arg;
        HIRNode *lowered = generate(current);
        if (!lowered)
          return nullptr;
        args->push_back(lowered);
        arg = arg->kind == AST_SEQ ? arg->seq.b : nullptr;
      }
      HIRNode *constructor =
          createCall(constructorName.c_str(), args, new SA::Type(VOID, nullptr));
      constructor->loc = node->loc;
      block->blockStmts->push_back(constructor);
    }
  }
  auto *result = new HIRNode(ASTKind::AST_VAR);
  result->name = strdup(temporary.c_str());
  result->type = node->type;
  result->loc = node->loc;
  block->blockStmts->push_back(result);
  return block;
}

HIRNode *HIRGenerator::emitClassDecl(ASTNode *node) {
  HIRNode *declaration = new HIRNode(ASTKind::AST_CLASS);
  declaration->structDec.name = strdup(node->classDecl.name);
  declaration->structDec.fields = new std::vector<Fields *>();
  declaration->type = node->type;
  declaration->loc = node->loc;
  const size_t fieldCount = ctx->sym.structFieldCount(node->classDecl.name);
  for (size_t index = 0; index < fieldCount; ++index) {
    const Fields *fieldNode =
        ctx->sym.structFieldAt(node->classDecl.name, index);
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
    declaration->structDec.fields->push_back(field);
  }

  auto *classBody = new HIRNode(ASTKind::AST_BLOCK);
  classBody->blockStmts = new std::vector<HIRNode *>();
  classBody->blockStmts->push_back(declaration);
  auto emitStaticFields = [this, node, classBody](auto &&self,
                                                 ASTNode *field) -> void {
    if (!field)
      return;
    if (field->kind == AST_SEQ) {
      self(self, field->seq.a);
      self(self, field->seq.b);
      return;
    }
    if (field->kind != AST_FIELD || !field->field.name)
      return;

    const std::string loweredName =
        std::string(node->classDecl.name) + "::" + *field->field.name;
    auto *target = new HIRNode(ASTKind::AST_VAR);
    target->name = strdup(loweredName.c_str());
    target->type = field->type;
    target->isglobal = true;
    auto *init = new HIRNode(ASTKind::AST_ASSIGN);
    init->assign.target = target;
    init->assign.value = field->field.defaultField
                             ? generate(field->field.defaultField)
                             : nullptr;
    init->assign.isDec = true;
    init->type = field->type;
    init->isglobal = true;
    init->isMutable = field->ismut;
    init->hasMutableInfo = true;
    classBody->blockStmts->push_back(init);
  };
  emitStaticFields(emitStaticFields, node->classDecl.staticFields);
  flattenSeq(node->classDecl.methods, classBody->blockStmts);
  classBody->loc = node->loc;
  return classBody;
}

HIRNode *HIRGenerator::emitStructMember(ASTNode *node) {
  if (!node || !node->member.target || !node->member.name)
    return nullptr;

  if (node->member.is_static) {
    auto *variable = new HIRNode(ASTKind::AST_VAR);
    const std::string loweredName =
        std::string(node->member.target->var) + "::" + *node->member.name;
    variable->name = strdup(loweredName.c_str());
    variable->type = node->type;
    variable->isglobal = true;
    variable->isMutable = node->member.is_mutable;
    variable->hasMutableInfo = true;
    variable->loc = node->loc;
    return variable;
  }

  auto *member = new HIRNode(ASTKind::AST_MEMBER);
  member->memberAccess.target = generate(node->member.target);
  if (member->memberAccess.target &&
      (member->memberAccess.target->kind == AST_PTR_INDEX ||
       member->memberAccess.target->kind == AST_PTR_SLOT_INDEX)) {
    auto *dereference = new HIRNode(ASTKind::AST_UNOP);
    dereference->binary.op = OP_DEREF;
    dereference->binary.left = member->memberAccess.target;
    dereference->type = node->member.target->type;
    dereference->loc = node->member.target->loc;
    member->memberAccess.target = dereference;
  }
  if (!currSelfClass.empty() && node->member.target->kind == AST_VAR &&
      node->member.target->var &&
      strcmp(node->member.target->var, "self") == 0) {
    auto *dereference = new HIRNode(ASTKind::AST_UNOP);
    dereference->binary.op = OP_DEREF;
    dereference->binary.left = member->memberAccess.target;
    dereference->type = node->member.target->type;
    dereference->loc = node->member.target->loc;
    member->memberAccess.target = dereference;
  }
  member->memberAccess.index = node->member.index;
  member->memberAccess.name = *node->member.name;
  member->type = node->type;
  member->loc = node->loc;
  member->isglobal = node->isglobal;
  return member;
}
