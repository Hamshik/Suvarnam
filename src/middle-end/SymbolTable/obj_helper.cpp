
#include "SymbolTable/SymbolTable.hpp"
#include "shared/HIRNode.hpp"
#include "shared/nodes.h"
#include "utils/error_handler/error.h"
#include <map>
#include <string>

void flattenField(ASTNode *node, std::map<std::string, Fields> &fieldMap,
                  std::vector<Fields *> &fieldOrder,
                  std::map<std::string, Fields> &staticFieldMap);

namespace {

exitcode_t flattenEnumVariants(const std::vector<ASTNode *> *nodes,
                               std::map<std::string, Fields> &fieldMap,
                               std::vector<Fields *> &fieldOrder) {
  if (!nodes)
    return SUCCESS;

  for (ASTNode *node : *nodes) {
    if (!node)
      continue;
    const char *name = nullptr;
    if (node->kind == AST_ENUM_IDENT) {
      const auto &assign = node->as<ASTAssign>();
      if (assign.lhs && assign.lhs->kind == AST_VAR) {
        const auto &varName = assign.lhs->as<std::string>();
        name = varName.empty() ? nullptr : varName.c_str();
      }
    } else if (node->kind == AST_ENUM_WITH_ARGS_IDENT) {
      const auto &callName = node->as<ASTCall>().name;
      name = callName.empty() ? nullptr : callName.c_str();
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
  }
  return SUCCESS;
}

void flattenFieldList(const std::vector<ASTNode *> *nodes,
                      std::map<std::string, Fields> &fieldMap,
                      std::vector<Fields *> &fieldOrder,
                      std::map<std::string, Fields> &staticFieldMap) {
  if (!nodes)
    return;
  for (ASTNode *node : *nodes)
    flattenField(node, fieldMap, fieldOrder, staticFieldMap);
}

} // namespace

void flattenField(ASTNode *node, std::map<std::string, Fields> &fieldMap,
                  std::vector<Fields *> &fieldOrder,
                  std::map<std::string, Fields> &staticFieldMap) {
  if (!node)
    return;

  if (node->kind == AST_CLASS) {
    const auto &classDecl = node->as<ASTClassDecl>();
    flattenFieldList(&classDecl.fields, fieldMap, fieldOrder, staticFieldMap);
    flattenFieldList(&classDecl.staticFields, fieldMap, fieldOrder,
                     staticFieldMap);
    return;
  }

  if (node->kind == AST_FIELD) {
    const auto &srcField = node->as<ASTField>();
    if (!srcField.name.empty()) {
      const std::string &fieldName = srcField.name;
      const bool duplicate =
          staticFieldMap.find(fieldName) != staticFieldMap.end() ||
          fieldMap.find(fieldName) != fieldMap.end();
      if (duplicate) {
        panic(node->loc, SEM_VAR_REDECL, srcField.name.c_str());
      } else {
        Fields field;
        field.nodePtrKind = Fields::NodePtrKind::AST;
        field.nodePtr.astNode = srcField.defaultField;
        field.name = fieldName;
        field.index = fieldOrder.size();
        field.isMut = node->ismut;
        field.type = node->type;
        field.isStatic = srcField.isStatic;
        field.access = srcField.access;
        if (srcField.isStatic) {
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
}

exitcode_t flattenEnumIdent(ASTNode *node,
                            std::map<std::string, Fields> &fieldMap,
                            std::vector<Fields *> &fieldOrder) {
  if (!node)
    return SUCCESS;
  if (node->kind == AST_ENUM)
    return flattenEnumVariants(&node->as<ASTEnum>().fields, fieldMap, fieldOrder);
  std::vector<ASTNode *> single{node};
  return flattenEnumVariants(&single, fieldMap, fieldOrder);
}
