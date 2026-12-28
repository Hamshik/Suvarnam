#include "SymbolTable/SymbolTableInternal.hpp"
#include "ast/ast.h"
#include "shared/HIRNode.hpp"
#include "HIRGen/HIRGen.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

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

// Normalizes variant/field entries into AST_FIELD nodes,
// preserving existing AST_FIELD nodes if already constructed.
std::vector<ASTNode *> *normalizeEnumFields(const std::vector<ASTNode *> *nodes,
                                            const SA::Location &fallbackLoc,
                                            bool hasConstructor) {
  auto *result = new std::vector<ASTNode *>();
  if (!nodes)
    return result;

  for (ASTNode *node : *nodes) {
    if (!node)
      continue;
    if (node->kind == AST_FIELD) {
      node->field.access = ACCESS_PUBLIC;
      node->field.hasExplicitAccess = true;
      result->push_back(node);
      continue;
    }

    if (node->kind == AST_ENUM_IDENT) {
      ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
      field->field.defaultField = hasConstructor ? nullptr : node->assign.rhs;
      field->field.name = new std::string(node->assign.lhs->var);
      field->field.isStatic = true;
      field->field.access = ACCESS_PUBLIC;
      field->field.hasExplicitAccess = true;
      result->push_back(field);
      continue;
    }
    if (node->kind == AST_ENUM_WITH_ARGS_IDENT && node->call.name && node->type &&
        node->type->kind == SA::USER_DEFINED && node->type->objType) {
      ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
      field->field.defaultField =
          hasConstructor
              ? nullptr
              : newClassInit(node->type->objType->c_str(), node->call.args,
                             node->loc);
      field->field.name = new std::string(node->call.name);
      field->field.isStatic = true;
      field->field.access = ACCESS_PUBLIC;
      field->field.hasExplicitAccess = true;
      result->push_back(field);
      continue;
    }
  }
  return result;
}

ASTNode *convertToClass(ASTNode *node, bool hasConstructor) {
  auto classNode = node->enums.classNode;
  auto *enumFields = node->enums.fields;
  SA::Location loc = classNode ? classNode->loc : node->loc;

  ASTNode *targetClass = classNode;
  if (!targetClass || targetClass->kind != AST_CLASS) {
    targetClass = makeASTNode(AST_CLASS, loc);
    std::string name = node->enums.name->var;
    targetClass->classDecl.name = dupCStr(name.c_str());
    targetClass->classDecl.fields = nullptr;
    targetClass->classDecl.methods = nullptr;
    targetClass->classDecl.staticFields = nullptr;
  }

  std::vector<ASTNode *> *normalizedFields =
      normalizeEnumFields(enumFields, loc, hasConstructor);
  if (!normalizedFields->empty()) {
    if (!targetClass->classDecl.staticFields) {
      targetClass->classDecl.staticFields = normalizedFields;
    } else {
      targetClass->classDecl.staticFields->insert(
          targetClass->classDecl.staticFields->end(),
          normalizedFields->begin(), normalizedFields->end());
      delete normalizedFields;
    }
  } else {
    delete normalizedFields;
  }

  return targetClass;
}

ASTNode *convertToPlainClass(ASTNode *enumNode) {
  SA::Location loc = enumNode ? enumNode->loc : SA::Location{};
  ASTNode *cls = makeASTNode(AST_CLASS, loc);

  std::string name = std::string(enumNode->enums.name->var);
  cls->classDecl.name = dupCStr(name.c_str());
  cls->classDecl.staticFields =
      normalizeEnumFields(enumNode->enums.fields, loc, false);
  cls->classDecl.methods = nullptr;
  cls->classDecl.fields = nullptr;

  return cls;
}
}//namespcae

HIRNode *HIRGenerator::emitEnum(ASTNode* node){
    switch (node->kind) {
        case AST_ENUM: {
            const std::string enumName =
                node->enums.name && node->enums.name->var
                    ? node->enums.name->var
                    : "";
            const std::string constructorName = enumName + "::init";
            const bool hasConstructor =
                node->enums.isClass && !enumName.empty() &&
                ctx->sym.fnFind(constructorName.c_str()) != nullptr;

            ASTNode *classNode = node->enums.isClass
                                     ? convertToClass(node, hasConstructor)
                                     : convertToPlainClass(node);
            HIRNode *lowered = generate(classNode);

            if (hasConstructor && node->enums.fields) {
              for (ASTNode *variant : *node->enums.fields) {
                if (!variant)
                  continue;
                const char *variantName = nullptr;
                std::vector<ASTNode *> *variantArgs = nullptr;
                if (variant->kind == AST_ENUM_WITH_ARGS_IDENT) {
                  variantName = variant->call.name;
                  variantArgs = variant->call.args;
                } else if (variant->kind == AST_ENUM_IDENT &&
                           !variant->assign.rhs && variant->assign.lhs &&
                           variant->assign.lhs->kind == AST_VAR) {
                  variantName = variant->assign.lhs->var;
                }
                if (!variantName)
                  continue;

                const std::string globalName = enumName + "::" + variantName;
                auto *receiver = new HIRNode(ASTKind::AST_VAR);
                receiver->name = strdup(globalName.c_str());
                receiver->type = variant->type;
                receiver->isglobal = true;
                receiver->loc = variant->loc;

                auto *addrOf = new HIRNode(ASTKind::AST_UNOP);
                addrOf->binary.op = OP_ADDR;
                addrOf->binary.left = receiver;
                addrOf->type = new SA::Type(PTR, variant->type);
                addrOf->loc = variant->loc;

                auto *args = new std::vector<HIRNode *>();
                args->push_back(addrOf);
                if (variantArgs) {
                  for (ASTNode *current : *variantArgs) {
                    HIRNode *loweredArg = generate(current);
                    if (loweredArg)
                      args->push_back(loweredArg);
                  }
                }

                HIRNode *ctorCall = createCall(constructorName.c_str(), args,
                                               new SA::Type(VOID, nullptr));
                ctorCall->loc = variant->loc;
                pendingGlobalInits.push_back(ctorCall);
              }
            }

            return lowered;
        }
        default: return nullptr;
    }
}