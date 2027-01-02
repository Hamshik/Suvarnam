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

ASTNode *makeASTAtLocation(ASTKind kind, const SA::Location &loc,
                           SA::Type *type = nullptr) {
  ASTNode *node = ::makeASTNode(kind);
  node->type = type;
  node->loc = loc;
  node->ismut = false;
  return node;
}

// Normalizes variant/field entries into AST_FIELD nodes,
// preserving existing AST_FIELD nodes if already constructed.
std::vector<ASTNode *> normalizeEnumFields(
    const std::vector<ASTNode *> &nodes, const SA::Location &fallbackLoc,
    bool hasConstructor) {
  std::vector<ASTNode *> result;

  for (ASTNode *node : nodes) {
    if (!node)
      continue;
    if (node->kind == AST_FIELD) {
      auto &field = node->as<ASTField>();
      field.access = ACCESS_PUBLIC;
      field.hasExplicitAccess = true;
      result.push_back(node);
      continue;
    }

    if (node->kind == AST_ENUM_IDENT) {
      const auto &assign = node->as<ASTAssign>();
      ASTNode *fieldNode = makeASTAtLocation(AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
      auto &field = fieldNode->as<ASTField>();
      field.defaultField = hasConstructor ? nullptr : assign.rhs;
      field.name = assign.lhs->as<std::string>();
      field.isStatic = true;
      field.access = ACCESS_PUBLIC;
      field.hasExplicitAccess = true;
      result.push_back(fieldNode);
      continue;
    }
    if (node->kind == AST_ENUM_WITH_ARGS_IDENT) {
      const auto &call = node->as<ASTCall>();
      if (!call.name.empty() && node->type &&
          node->type->kind == SA::USER_DEFINED && node->type->objType) {
      ASTNode *fieldNode = makeASTAtLocation(
          AST_FIELD, node->loc.filename ? node->loc : fallbackLoc, node->type);
        auto &field = fieldNode->as<ASTField>();
        field.defaultField = nullptr;
        if (!hasConstructor) {
          ASTNode *init = makeASTAtLocation(AST_CLASS_INIT, node->loc);
          init->as<ASTClassInit>().name = *node->type->objType;
          init->as<ASTClassInit>().fields = call.args;
          field.defaultField = init;
        }
        field.name = call.name;
        field.isStatic = true;
        field.access = ACCESS_PUBLIC;
        field.hasExplicitAccess = true;
        result.push_back(fieldNode);
        continue;
      }
    }
  }
  return result;
}

ASTNode *convertToClass(ASTNode *node, bool hasConstructor) {
  const auto &enums = node->as<ASTEnum>();
  auto classNode = enums.classNode;
  const auto &enumFields = enums.fields;
  SA::Location loc = classNode ? classNode->loc : node->loc;

  ASTNode *targetClass = classNode;
  if (!targetClass || targetClass->kind != AST_CLASS) {
    targetClass = makeASTAtLocation(AST_CLASS, loc);
    auto &classDecl = targetClass->as<ASTClassDecl>();
    classDecl.name = enums.name->as<std::string>();
    classDecl.fields.clear();
    classDecl.methods.clear();
    classDecl.staticFields.clear();
  }

  auto &classDecl = targetClass->as<ASTClassDecl>();
  std::vector<ASTNode *> normalizedFields =
      normalizeEnumFields(enumFields, loc, hasConstructor);
  if (!normalizedFields.empty()) {
    classDecl.staticFields.insert(classDecl.staticFields.end(),
                                  normalizedFields.begin(),
                                  normalizedFields.end());
  }

  return targetClass;
}

ASTNode *convertToPlainClass(ASTNode *enumNode) {
  const auto &enums = enumNode->as<ASTEnum>();
  SA::Location loc = enumNode ? enumNode->loc : SA::Location{};
  ASTNode *cls = makeASTAtLocation(AST_CLASS, loc);
  auto &classDecl = cls->as<ASTClassDecl>();

  classDecl.name = enums.name->as<std::string>();
  classDecl.staticFields = normalizeEnumFields(enums.fields, loc, false);
  classDecl.methods.clear();
  classDecl.fields.clear();

  return cls;
}
}//namespcae

HIRNode *HIRGenerator::emitEnum(ASTNode* node){
    switch (node->kind) {
        case AST_ENUM: {
            const auto &enums = node->as<ASTEnum>();
            const std::string enumName =
                enums.name && enums.name->kind == AST_VAR
                    ? enums.name->as<std::string>()
                    : "";
            const std::string constructorName = enumName + "::init";
            const bool hasConstructor =
                enums.isClass && !enumName.empty() &&
                ctx->sym.fnFind(constructorName.c_str()) != nullptr;

            ASTNode *classNode = enums.isClass
                                     ? convertToClass(node, hasConstructor)
                                     : convertToPlainClass(node);
            HIRNode *lowered = generate(classNode);

            if (hasConstructor) {
              for (ASTNode *variant : enums.fields) {
                if (!variant)
                  continue;
                std::string variantName;
                const std::vector<ASTNode *> *variantArgs = nullptr;
                if (variant->kind == AST_ENUM_WITH_ARGS_IDENT) {
                  const auto &call = variant->as<ASTCall>();
                  variantName = call.name;
                  variantArgs = &call.args;
                } else if (variant->kind == AST_ENUM_IDENT) {
                  const auto &assign = variant->as<ASTAssign>();
                  if (!assign.rhs && assign.lhs && assign.lhs->kind == AST_VAR) {
                    variantName = assign.lhs->as<std::string>();
                  }
                }
                if (variantName.empty())
                  continue;

                const std::string globalName = enumName + "::" + variantName;
                auto *receiver = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
                receiver->as<std::string>() = globalName;
                receiver->type = variant->type;
                receiver->isglobal = true;
                receiver->loc = variant->loc;

                auto *addrOf = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
                auto &addrBin = addrOf->as<HIRBinary>();
                addrBin.op = OP_ADDR;
                addrBin.left = receiver;
                addrOf->type = ctx->arena.make<SA::Type>(PTR, variant->type);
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
                                               ctx->arena.make<SA::Type>(VOID, nullptr));
                ctorCall->loc = variant->loc;
                pendingGlobalInits.push_back(ctorCall);
              }
            }

            return lowered;
        }
        default: return nullptr;
    }
}
