#include "SymbolTable/SymbolTable.hpp"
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
                  std::map<std::string, Fields> &staticFieldMap);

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

exitcode_t flattenEnumIdent(ASTNode *node,
                            std::map<std::string, Fields> &fieldMap,
                            std::vector<Fields *> &fieldOrder);

exitcode_t SemanticSymTable::declareEnum(std::string name, ASTNode *n) {
  if (!n || n->kind != AST_ENUM)
    return TYPE_MISMATCH;

  if (n->enums.isClass) {
    if (structExists(name) != SUCCESS)
      return TYPE_MISMATCH;

    auto fields = staticFields.find(name);
    if (fields == staticFields.end())
      return TYPE_MISMATCH;

    std::map<std::string, Fields> variants;
    std::vector<Fields *> variantOrder;
    const exitcode_t result = flattenEnumIdent(n, variants, variantOrder);
    if (result != SUCCESS)
      return result;

    for (const auto &[variantName, field] : variants) {
      if (fields->second->find(variantName) != fields->second->end()) {
        panic(n->loc, SEM_VAR_REDECL, variantName.c_str());
        return REDECLARATION;
      }
    }
    for (auto &[variantName, field] : variants)
      fields->second->emplace(variantName, std::move(field));
    return SUCCESS;
  }

  if (structExists(name) == SUCCESS)
    return REDECLARATION;

  staticFields[name] = std::make_unique<std::map<std::string, Fields>>();
  structFieldOrder[name] = {};
  structDefinitions[name] = n;

  std::vector<Fields *> enumVariantOrder;
  const exitcode_t result =
      flattenEnumIdent(n, *staticFields[name], enumVariantOrder);
  if (result != SUCCESS) {
    structFieldOrder.erase(name);
    structDefinitions.erase(name);
    staticFields.erase(name);
  }
  return result;
}