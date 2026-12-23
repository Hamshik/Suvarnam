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

namespace {

std::vector<ASTNode *> &collectStructInitEntries(ASTNode *fields) {
  auto entries = new std::vector<ASTNode *>();
  for (ASTNode *entry = fields; entry;) {
    if (entry->kind == AST_SEQ) {
      entries->push_back(entry->seq.a);
      entry = entry->seq.b;
    } else {
      entries->push_back(entry);
      break;
    }
  }
  return *entries;
}

} // namespace

void Semantic::validateStructLayouts(ASTNode *root) {
  enum class VisitState { VISITING, DONE };
  std::unordered_map<std::string, VisitState> states;
  std::vector<std::string> path;

  std::function<ASTNode *(ASTNode *, const std::string &)> findFieldNode =
      [&](ASTNode *node, const std::string &fieldName) -> ASTNode * {
    if (!node)
      return nullptr;
    if (node->kind == AST_SEQ) {
      if (ASTNode *found = findFieldNode(node->seq.a, fieldName))
        return found;
      return findFieldNode(node->seq.b, fieldName);
    }
    if (node->kind == AST_FIELD && node->field.name &&
        *node->field.name == fieldName)
      return node;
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
                                 ? findFieldNode(definition->classDecl.fields,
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
    if (node->kind == AST_SEQ) {
      visitDeclarations(node->seq.a);
      visitDeclarations(node->seq.b);
    } else if (node->kind == AST_CLASS && node->classDecl.name) {
      const std::string name = node->classDecl.name;
      if (states.find(name) == states.end())
        visit(name);
    }
  };
  visitDeclarations(root);
}

SA::Type *Semantic::checkStruct(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;

  std::string structName = n->classDecl.name ? n->classDecl.name : "";
  if (structName.empty())
    return nullptr;

  if (ctx->sym.structExists(structName) != exitcode::SUCCESS)
    ctx->sym.classDeclare(structName, n);
  else if (ctx->sym.structDefinition(structName) != n) {
    panic(n->loc, SEM_VAR_REDECL, structName.c_str());
    return nullptr;
  }

  if (!n->type)
    n->type = new SA::Type(new std::string(structName), nullptr);

  std::function<void(ASTNode *)> checkFieldDefaults = [&](ASTNode *fieldNode) {
    if (!fieldNode)
      return;
    if (fieldNode->kind == AST_SEQ) {
      checkFieldDefaults(fieldNode->seq.a);
      checkFieldDefaults(fieldNode->seq.b);
      return;
    }
    if (fieldNode->kind != AST_FIELD || !fieldNode->field.defaultField)
      return;
    if (!fieldNode->type) {
      SA::Type *inferredType = checkExpr(fieldNode->field.defaultField);
      fieldNode->type = (!inferredType || inferredType->isPoisonTy())
                            ? SA::Type::poison()
                            : inferredType;
      if (fieldNode->field.name) {
        const Fields *symFieldConst =
            fieldNode->field.isStatic
                ? ctx->sym.staticField(structName, *fieldNode->field.name)
                : ctx->sym.structField(structName, *fieldNode->field.name);
        if (Fields *symField = const_cast<Fields *>(symFieldConst))
          symField->type = fieldNode->type;
      }
      return;
    }

    if (fieldNode->type->kind == SA::PRIMITIVE &&
        isNumeric(fieldNode->type->base))
      forceNumericType(fieldNode->field.defaultField, fieldNode->type->base);

    SA::Type *expectedType = fieldNode->type;
    SA::Type *actualType =
        checkExpr(fieldNode->field.defaultField, expectedType);
    if (!actualType || actualType->isPoisonTy())
      return;

    const bool numericCompatible = fieldNode->type->kind == SA::PRIMITIVE &&
                                   actualType->kind == SA::PRIMITIVE &&
                                   isNumeric(fieldNode->type->base) &&
                                   isNumeric(actualType->base);
    if (!typesAreEqual(fieldNode->type, actualType) && !numericCompatible)
      panic(fieldNode->field.defaultField->loc, SEM_OTHER_ERROR,
            logfMsg("default value type does not match class field '%s'",
                    fieldNode->field.name ? fieldNode->field.name->c_str()
                                          : "<unnamed>"));
  };
  checkFieldDefaults(n->classDecl.fields);
  checkFieldDefaults(n->classDecl.staticFields);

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
    if (!entry || entry->kind != AST_FIELD || !entry->field.name ||
        !entry->field.defaultField) {
      panic(entry ? entry->loc : initializer->loc, SEM_OTHER_ERROR,
            "Do not mix named and positional struct fields");
      return nullptr;
    }

    const std::string &fieldName = *entry->field.name;
    field = ctx->sym.structField(structName, fieldName);
    if (!field) {
      panic(entry->loc, SEM_OTHER_ERROR,
            logfMsg("struct '%s' has no field named '%s'", structName.c_str(),
                    fieldName.c_str()));
      return nullptr;
    }
    if (!initialized.insert(fieldName).second) {
      panic(entry->loc, SEM_VAR_REDECL, fieldName.c_str());
      return nullptr;
    }
    value = entry->field.defaultField;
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
  if (!n || !n->classInit.name)
    return nullptr;

  const std::string structName = n->classInit.name;
  if (ctx->sym.structExists(structName) != exitcode::SUCCESS) {
    panic(n->loc, SEM_VAR_UNDECL, structName.c_str());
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

  const std::vector<ASTNode *> entries =
      collectStructInitEntries(n->classInit.fields);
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
