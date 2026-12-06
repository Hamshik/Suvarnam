#include "SymbolTable/SymbolTable.hpp"
#include "shared/HIRNode.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "HIRGen/HIRGen.hpp"
#include "utils/error_handler/error.h"
#include <cstring>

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
  for (ASTNode *field = node->classDecl.staticFields; field;) {
    ASTNode *current = field->kind == AST_SEQ ? field->seq.a : field;
    ASTNode *next = field->kind == AST_SEQ ? field->seq.b : nullptr;
    if (current && current->kind == AST_FIELD) {
      const std::string loweredName =
          std::string(node->classDecl.name) + "::" + *current->field.name;
      auto *target = new HIRNode(ASTKind::AST_VAR);
      target->name = strdup(loweredName.c_str());
      target->type = current->type;
      target->isglobal = true;
      auto *init = new HIRNode(ASTKind::AST_ASSIGN);
      init->assign.target = target;
      init->assign.value = current->field.defaultField
                               ? generate(current->field.defaultField)
                               : nullptr;
      init->assign.isDec = true;
      init->type = current->type;
      init->isglobal = true;
      init->isMutable = current->ismut;
      init->hasMutableInfo = true;
      classBody->blockStmts->push_back(init);
    }
    field = next;
  }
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
