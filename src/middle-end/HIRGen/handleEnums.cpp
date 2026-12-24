#include "ast/ast.h"
#include "shared/HIRNode.hpp"
#include "HIRGen/HIRGen.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include <cstddef>

namespace {

ASTNode *makeASTNode(ASTKind kind, const SA::Location &loc, SA::Type *type = nullptr) {
  ASTNode *node = new ASTNode();
  node->kind = kind;
  node->type = type;
  node->loc = loc;
  node->ismut = false;
  return node;
}

char *dupCStr(const char *src) {
  if (!src) return nullptr;
  size_t len = std::strlen(src) + 1;
  char *copy = new char[len];
  std::memcpy(copy, src, len);
  return copy;
}

// Normalizes variant/field entries into AST_FIELD nodes under AST_SEQ,
// preserving existing AST_FIELD nodes if already constructed.
ASTNode *normalizeEnumFields(ASTNode *node, const SA::Location &fallbackLoc) {
  if (!node) return nullptr;

  if (node->kind == AST_SEQ) {
    ASTNode *left = normalizeEnumFields(node->seq.a, fallbackLoc);
    ASTNode *right = normalizeEnumFields(node->seq.b, fallbackLoc);
    if (!left) return right;
    if (!right) return left;

    ASTNode *seq = makeASTNode(AST_SEQ, node->loc);
    seq->seq.a = left;
    seq->seq.b = right;
    return seq;
  }

  if (node->kind == AST_FIELD) {
    node->field.access = ACCESS_PUBLIC;
    node->field.hasExplicitAccess = true;
    return node;
  }

  if (node->kind == AST_ENUM_IDENT) {
    ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
    field->field.defaultField = node->assign.rhs;
    field->field.name =  new std::string(node->assign.lhs->var);
    field->field.isStatic = true;
    field->field.access = ACCESS_PUBLIC;
    field->field.hasExplicitAccess = true;
    return field;
  }
  if (node->kind == AST_ENUM_WITH_ARGS_IDENT && node->call.name && node->type &&
      node->type->kind == SA::USER_DEFINED && node->type->objType) {
    ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
    field->field.defaultField = newClassInit(node->type->objType->c_str(), node->call.args, node->loc);
    field->field.name = new std::string(node->call.name);
    field->field.isStatic = true;
    field->field.access = ACCESS_PUBLIC;
    field->field.hasExplicitAccess = true;
    return field;
  }
  return nullptr;
}

ASTNode *convertToClass(ASTNode *node) {
  auto classNode = node->enums.classNode;
  auto enumFields = node->enums.fields;
  SA::Location loc = classNode ? classNode->loc
                               : (enumFields ? enumFields->loc : SA::Location{});

  ASTNode *targetClass = classNode;
  if (!targetClass || targetClass->kind != AST_CLASS) {
    targetClass = makeASTNode(AST_CLASS, loc);
    std::string name = node->enums.name->var;
    targetClass->classDecl.name = dupCStr(name.c_str());
    targetClass->classDecl.fields = nullptr;
    targetClass->classDecl.methods = nullptr;
    targetClass->classDecl.staticFields = nullptr;
  }

  ASTNode *normalizedFields = normalizeEnumFields(enumFields, loc);
  if (normalizedFields) {
    if (!targetClass->classDecl.staticFields) {
      targetClass->classDecl.staticFields = normalizedFields;
    } else {
      ASTNode *seq = makeASTNode(AST_SEQ, loc);
      seq->seq.a = targetClass->classDecl.staticFields;
      seq->seq.b = normalizedFields;
      targetClass->classDecl.staticFields = seq;
    }
  }

  return targetClass;
}

ASTNode *convertToPlainClass(ASTNode *enumNode) {
  SA::Location loc = enumNode ? enumNode->loc : SA::Location{};
  ASTNode *cls = makeASTNode(AST_CLASS, loc);

  std::string name = std::string(enumNode->enums.name->var);
  cls->classDecl.name = dupCStr(name.c_str());
  cls->classDecl.staticFields = normalizeEnumFields(enumNode->enums.fields, loc);
  cls->classDecl.methods = nullptr;
  cls->classDecl.fields = nullptr;

  return cls;
}
}//namespcae

HIRNode *HIRGenerator::emitEnum(ASTNode* node){
    switch (node->kind) {
        case AST_ENUM: {
            ASTNode* classNode = node->enums.isClass ? convertToClass(node) :
            convertToPlainClass(node);
            return generate(classNode);
        }
        default: return nullptr;
    }
}