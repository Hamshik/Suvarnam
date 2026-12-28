#include "SymbolTable/SymbolTable.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <unordered_map>
#include <string>
#include <unordered_set>
#include <vector>

void Semantic::validateStructLayouts(ASTNode *root) {
  enum class VisitState { VISITING, DONE };
  std::unordered_map<std::string, VisitState> states;
  std::vector<std::string> path;

  auto findFieldNode = [&](const std::vector<ASTNode *> *fields,
                           const std::string &fieldName) -> ASTNode * {
    if (!fields)
      return nullptr;
    for (ASTNode *node : *fields) {
      if (node && node->kind == AST_FIELD &&
          node->as<ASTField>().name == fieldName)
        return node;
    }
    return nullptr;
  };

  std::function<void(const std::string &)> visit = [&](const std::string &name) {
    states[name] = VisitState::VISITING;
    path.push_back(name);

    const size_t fieldCount = ctx->sym.structFieldCount(name);
    for (size_t index = 0; index < fieldCount; ++index) {
      const Fields *field = ctx->sym.structFieldAt(name, index);
      if (!field || !field->type)
        continue;

      // Pointers and lists are represented indirectly, so they do not embed
      // the referenced struct's storage in this struct's layout.
      SA::Type *fieldType = field->type;
      bool indirect = false;
      while (fieldType && fieldType->kind == SA::PRIMITIVE &&
             (fieldType->base == PTR || fieldType->base == LIST)) {
        indirect = true;
        fieldType = fieldType->inner;
      }
      if (indirect || !fieldType || fieldType->kind != SA::USER_DEFINED ||
          !fieldType->objType)
        continue;

      const std::string &target = *fieldType->objType;
      if (ctx->sym.structExists(target) != SUCCESS)
        continue;

      auto state = states.find(target);
      if (state != states.end() && state->second == VisitState::VISITING) {
        std::string cycle;
        auto cycleStart = std::find(path.begin(), path.end(), target);
        for (auto it = cycleStart; it != path.end(); ++it) {
          if (!cycle.empty())
            cycle += " -> ";
          cycle += *it;
        }
        cycle += " -> " + target;

        ASTNode *definition = ctx->sym.structDefinition(name);
        ASTNode *fieldNode = definition
                                 ? findFieldNode(definition->as<ASTClassDecl>().fields,
                                                 field->name)
                                 : nullptr;
        const SA::Location location = fieldNode ? fieldNode->loc : root->loc;
        panic(location, SEM_OTHER_ERROR,
              logfMsg("field '%s' creates an infinitely sized recursive "
                      "struct (%s)",
                      field->name.c_str(), cycle.c_str()));
      } else if (state == states.end()) {
        visit(target);
      }
    }

    path.pop_back();
    states[name] = VisitState::DONE;
  };

  std::function<void(ASTNode *)> visitDeclarations = [&](ASTNode *node) {
    if (!node)
      return;
    if (node->kind == AST_BLOCK) {
      if (const auto *block = node->tryAs<ASTBlock>(); block && block->stmts) {
        for (ASTNode *stmt : *block->stmts)
          visitDeclarations(stmt);
      }
    } else if (node->kind == AST_CLASS) {
      const std::string &name = node->as<ASTClassDecl>().name;
      if (!name.empty() && states.find(name) == states.end())
        visit(name);
    }
  };
  visitDeclarations(root);
}

SA::Type *Semantic::checkStruct(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;

  const auto &classDecl = n->as<ASTClassDecl>();
  const std::string &structName = classDecl.name;
  if (structName.empty())
    return nullptr;

  if (ctx->sym.structExists(structName) != exitcode::SUCCESS)
    ctx->sym.classDeclare(const_cast<std::string &>(structName), n);
  else if (ctx->sym.structDefinition(structName) != n) {
    panic(n->loc, SEM_VAR_REDECL, structName);
    return nullptr;
  }

  if (!n->type)
    n->type = new SA::Type(new std::string(structName), nullptr);

  auto checkFieldDefaults = [&](const std::vector<ASTNode *> *fields) {
    if (!fields)
      return;
    for (ASTNode *fieldNode : *fields) {
      if (!fieldNode || fieldNode->kind != AST_FIELD)
        continue;
      auto &field = fieldNode->as<ASTField>();
      if (!field.defaultField)
        continue;
      if (!fieldNode->type) {
        SA::Type *inferredType = checkExpr(field.defaultField);
        fieldNode->type = (!inferredType || inferredType->isPoisonTy())
                              ? SA::Type::poison()
                              : inferredType;
        if (!field.name.empty()) {
          const Fields *symFieldConst =
              field.isStatic
                  ? ctx->sym.staticField(structName, field.name)
                  : ctx->sym.structField(structName, field.name);
          if (Fields *symField = const_cast<Fields *>(symFieldConst))
            symField->type = fieldNode->type;
        }
        continue;
      }

      if (fieldNode->type->kind == SA::PRIMITIVE &&
          isNumeric(fieldNode->type->base))
        forceNumericType(field.defaultField, fieldNode->type->base);

      SA::Type *expectedType = fieldNode->type;
      SA::Type *actualType =
          checkExpr(field.defaultField, expectedType);
      if (!actualType || actualType->isPoisonTy())
        return;

      const bool numericCompatible = fieldNode->type->kind == SA::PRIMITIVE &&
                                     actualType->kind == SA::PRIMITIVE &&
                                     isNumeric(fieldNode->type->base) &&
                                     isNumeric(actualType->base);
      if (!typesAreEqual(fieldNode->type, actualType) && !numericCompatible)
        panic(field.defaultField->loc, SEM_OTHER_ERROR,
              logfMsg("default value type does not match class field '%s'",
                      !field.name.empty() ? field.name.c_str()
                                          : "<unnamed>"));
    }
  };
  checkFieldDefaults(classDecl.fields);
  checkFieldDefaults(classDecl.staticFields);

  if (!type || (type->kind == SA::PRIMITIVE && type->base == UNKNOWN))
    type = n->type;

  return n->type;
}

const Fields *Semantic::resolveStructInitField(
    ASTNode *initializer, const std::string &structName, ASTNode *entry,
    size_t index, bool named, std::unordered_set<std::string> &initialized,
    ASTNode *&value) {
  const Fields *field = nullptr;
  value = entry;

  if (named) {
    if (!entry || entry->kind != AST_FIELD) {
      panic(entry ? entry->loc : initializer->loc, SEM_OTHER_ERROR,
            "Do not mix named and positional struct fields");
      return nullptr;
    }
    const auto &entryField = entry->as<ASTField>();
    if (entryField.name.empty() || !entryField.defaultField) {
      panic(entry->loc, SEM_OTHER_ERROR,
            "Do not mix named and positional struct fields");
      return nullptr;
    }

    const std::string &fieldName = entryField.name;
    field = ctx->sym.structField(structName, fieldName);
    if (!field) {
      panic(entry->loc, SEM_OTHER_ERROR,
            logfMsg("struct '%s' has no field named '%s'", structName.c_str(),
                    fieldName.c_str()));
      return nullptr;
    }
    if (!initialized.insert(fieldName).second) {
      panic(entry->loc, SEM_VAR_REDECL, fieldName);
      return nullptr;
    }
    value = entryField.defaultField;
  } else {
    if (entry && entry->kind == AST_FIELD) {
      panic(entry->loc, SEM_OTHER_ERROR,
            "Do not mix named and positional struct fields");
      return nullptr;
    }
    field = ctx->sym.structFieldAt(structName, index);
    if (!field) {
      panic(entry ? entry->loc : initializer->loc, SEM_OTHER_ERROR,
            "Too many positional struct fields");
      return nullptr;
    }
  }

  if (!field->type || field->name.empty()) {
    panic(entry ? entry->loc : initializer->loc, INTERNAL_ERROR,
          "Struct field has no type or name");
    return nullptr;
  }
  return field;
}

bool Semantic::validateStructInitFieldValue(ASTNode *initializer,
                                            const Fields *field,
                                            ASTNode *value) {
  SA::Type *expectedType = field->type;
  SA::Type *valueType = checkExpr(value, expectedType);
  if (!valueType ||
      (!typesAreEqual(field->type, valueType) &&
       !(field->type->kind == SA::PRIMITIVE &&
         valueType->kind == SA::PRIMITIVE && isNumeric(field->type->base) &&
         isNumeric(valueType->base)))) {
    panic(value ? value->loc : initializer->loc, SEM_OTHER_ERROR,
          logfMsg("type mismatch for struct field '%s'", field->name.c_str()));
    return false;
  }
  return true;
}

bool Semantic::checkStructInitRequiredFields(
    ASTNode *initializer, const std::string &structName,
    const std::vector<ASTNode *> &entries, bool named,
    const std::unordered_set<std::string> &initialized) {
  const size_t fieldCount = ctx->sym.structFieldCount(structName);
  for (size_t index = 0; index < fieldCount; ++index) {
    const Fields *field = ctx->sym.structFieldAt(structName, index);
    if (!field || field->name.empty())
      continue;
    if (initialized.count(field->name) != 0)
      continue;
    if (field->nodePtrKind == Fields::NodePtrKind::AST &&
        field->nodePtr.astNode)
      continue;
    if (!named && index < entries.size())
      continue;

    panic(initializer->loc, SEM_OTHER_ERROR,
          logfMsg("missing required struct field '%s'", field->name.c_str()));
    return false;
  }
  return true;
}

SA::Type *Semantic::checkStructInit(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;
  const auto &classInit = n->as<ASTClassInit>();
  if (classInit.name.empty())
    return nullptr;

  const std::string &structName = classInit.name;
  if (ctx->sym.structExists(structName) != exitcode::SUCCESS) {
    panic(n->loc, SEM_VAR_UNDECL, structName);
    return nullptr;
  }

  SA::Type *structType = new SA::Type(new std::string(structName), nullptr);
  const bool inferredType = type && type->kind == SA::PRIMITIVE &&
                            (type->base == UNKNOWN || type->base == ANY);
  if (type && !inferredType &&
      !(type->kind == SA::USER_DEFINED && type->objType &&
        *type->objType == structName)) {
    panic(
        n->loc, SEM_OTHER_ERROR,
        logfMsg("struct initializer for '%s' does not match the expected type",
                structName.c_str()));
    return nullptr;
  }

  const std::vector<ASTNode *> emptyEntries;
  const std::vector<ASTNode *> &entries =
      classInit.fields ? *classInit.fields : emptyEntries;
  const bool named =
      !entries.empty() && entries.front() && entries.front()->kind == AST_FIELD;
  std::unordered_set<std::string> initialized;

  for (size_t index = 0; index < entries.size(); ++index) {
    ASTNode *entry = entries[index];
    ASTNode *value = nullptr;
    const Fields *field = resolveStructInitField(n, structName, entry, index,
                                                 named, initialized, value);
    if (!field || !validateStructInitFieldValue(n, field, value))
      return nullptr;
  }

  if (!checkStructInitRequiredFields(n, structName, entries, named,
                                     initialized))
    return nullptr;

  n->type = structType;
  type = structType;
  return n->type;
}
