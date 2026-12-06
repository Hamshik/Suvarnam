#include "SymbolTable/SymbolTableInternal.hpp"
#include "shared/enums.h"
#include "utils/error_handler/error.h"
#include <memory>
#include <utility>

exitcode SemanticSymTable::structExists(const std::string &name) const {
  if (structs.find(name) != structs.end())
    return SUCCESS;
  return NOT_DECLARED;
}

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

void SemanticSymTable::classDeclare(std::string &name, ASTNode *node) {
  if (structExists(name) == exitcode::SUCCESS){
    panic(node->loc, SEM_VAR_REDECL, name.c_str());
    return;
  }

  structs[name] = std::make_unique<std::map<std::string, Fields>>();
  staticFields[name] = std::make_unique<std::map<std::string, Fields>>();
  structFieldOrder[name] = {};
  structDefinitions[name] = node;
  flattenField(node, *structs[name], structFieldOrder[name],
               *staticFields[name]);

  return;
}

const Fields *SemanticSymTable::structField(
    const std::string &structName, const std::string &fieldName) const {
  auto fields = structs.find(structName);
  if (fields == structs.end())
    return nullptr;
  auto field = fields->second->find(fieldName);
  return field == fields->second->end() ? nullptr : &field->second;
}

const Fields *SemanticSymTable::staticField(
    const std::string &structName, const std::string &fieldName) const {
  auto fields = staticFields.find(structName);
  if (fields == staticFields.end())
    return nullptr;
  auto field = fields->second->find(fieldName);
  return field == fields->second->end() ? nullptr : &field->second;
}

const Fields *SemanticSymTable::structFieldAt(const std::string &structName,
                                              size_t index) const {
  auto fields = structFieldOrder.find(structName);
  if (fields == structFieldOrder.end() || index >= fields->second.size())
    return nullptr;
  return fields->second[index];
}

size_t SemanticSymTable::structFieldCount(const std::string &structName) const {
  auto fields = structFieldOrder.find(structName);
  return fields == structFieldOrder.end() ? 0 : fields->second.size();
}

ASTNode *SemanticSymTable::structDefinition(
    const std::string &structName) const {
  auto definition = structDefinitions.find(structName);
  return definition == structDefinitions.end() ? nullptr : definition->second;
}
