
#include "SymbolTable/SymbolTable.hpp"
#include "shared/HIRNode.hpp"
#include "shared/nodes.h"
#include "utils/error_handler/error.h"
#include <map>
#include <string>

namespace {

exitcode_t flattenEnumVariants(ASTNode *node,
                               std::map<std::string, Fields> &fieldMap,
                               std::vector<Fields *> &fieldOrder) {
  if (!node)
    return SUCCESS;

  if (node->kind == AST_SEQ) {
    const exitcode_t left =
        flattenEnumVariants(node->seq.a, fieldMap, fieldOrder);
    if (left != SUCCESS)
      return left;
    return flattenEnumVariants(node->seq.b, fieldMap, fieldOrder);
  }

  if (node->kind == AST_ENUM) {
    if (node->enums.isClass)
      return TYPE_MISMATCH;
    return flattenEnumVariants(node->enums.fields, fieldMap, fieldOrder);
  }

  const char *name = nullptr;
  if (node->kind == AST_ENUM_IDENT && node->assign.lhs &&
      node->assign.lhs->kind == AST_VAR) {
    name = node->assign.lhs->var;
  } else if (node->kind == AST_ENUM_WITH_ARGS_IDENT) {
    name = node->call.name;
  }
  if (!name || !*name) {
    panic(node->loc, SEM_OTHER_ERROR, "Invalid enum variant");
    return TYPE_MISMATCH;
  }

  auto [it, inserted] = fieldMap.try_emplace(name);
  if (!inserted) {
    panic(node->loc, SEM_VAR_REDECL, name);
    return REDECLARATION;
  }

  Fields &field = it->second;
  field.nodePtrKind = Fields::NodePtrKind::AST;
  field.nodePtr.astNode = node;
  field.name = name;
  field.index = fieldOrder.size();
  field.type = node->type;
  field.access = ACCESS_PUBLIC;
  field.isStatic = true;
  fieldOrder.push_back(&field);
  return SUCCESS;
}

} // namespace

void flattenField(ASTNode *node, std::map<std::string, Fields> &fieldMap,
                  std::vector<Fields *> &fieldOrder,
                  std::map<std::string, Fields> &staticFieldMap) {
  if (!node)
    return;

  if (node->kind == AST_CLASS){
    flattenField(node->classDecl.fields, fieldMap, fieldOrder, staticFieldMap);
    flattenField(node->classDecl.staticFields, fieldMap, fieldOrder,
                 staticFieldMap);
    return;
  }

  if (node->kind == AST_SEQ) {
    flattenField(node->seq.a, fieldMap, fieldOrder, staticFieldMap);
    flattenField(node->seq.b, fieldMap, fieldOrder, staticFieldMap);
    return;
  }

  if (node->kind == AST_FIELD && node->field.name) {
    const std::string &fieldName = *node->field.name;
    const bool duplicate =
        staticFieldMap.find(fieldName) != staticFieldMap.end() ||
        fieldMap.find(fieldName) != fieldMap.end();
    if (duplicate) {
      panic(node->loc, SEM_VAR_REDECL, node->field.name->c_str());
    } else {
      Fields field;
      field.nodePtrKind = Fields::NodePtrKind::AST;
      field.nodePtr.astNode = node->field.defaultField;
      field.name = fieldName;
      field.index = fieldOrder.size();
      field.isMut = node->ismut;
      field.type = node->type;
      field.isStatic = node->field.isStatic;
      field.access = node->field.access;
      if (node->field.isStatic) {
        staticFieldMap.emplace(fieldName, std::move(field));
      } else {
        auto [insertedField, inserted] =
            fieldMap.emplace(fieldName, std::move(field));
        if (inserted)
          fieldOrder.push_back(&insertedField->second);
      }
    }
  }
}

exitcode_t flattenEnumIdent(ASTNode *node,
                            std::map<std::string, Fields> &fieldMap,
                            std::vector<Fields *> &fieldOrder) {
  return flattenEnumVariants(node, fieldMap, fieldOrder);
}