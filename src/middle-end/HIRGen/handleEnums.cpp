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

void collectEnumVariants(ASTNode *node, std::vector<ASTNode *> &variants) {
  if (!node)
    return;
  if (node->kind == AST_SEQ) {
    collectEnumVariants(node->seq.a, variants);
    collectEnumVariants(node->seq.b, variants);
    return;
  }
  variants.push_back(node);
}

// Normalizes variant/field entries into AST_FIELD nodes under AST_SEQ,
// preserving existing AST_FIELD nodes if already constructed.
ASTNode *normalizeEnumFields(ASTNode *node, const SA::Location &fallbackLoc,
                             bool hasConstructor) {
  if (!node) return nullptr;

  if (node->kind == AST_SEQ) {
    ASTNode *left =
        normalizeEnumFields(node->seq.a, fallbackLoc, hasConstructor);
    ASTNode *right =
        normalizeEnumFields(node->seq.b, fallbackLoc, hasConstructor);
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
    ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename.empty() ? node->loc : fallbackLoc, node->type);
    field->field.defaultField = hasConstructor ? nullptr : node->assign.rhs;
    field->field.name =  new std::string(node->assign.lhs->var);
    field->field.isStatic = true;
    field->field.access = ACCESS_PUBLIC;
    field->field.hasExplicitAccess = true;
    return field;
  }
  if (node->kind == AST_ENUM_WITH_ARGS_IDENT && node->call.name && node->type &&
      node->type->kind == SA::USER_DEFINED && node->type->objType) {
    ASTNode *field = makeASTNode(AST_FIELD, node->loc.filename.empty() ? node->loc : fallbackLoc, node->type);
    field->field.defaultField =
        hasConstructor
            ? nullptr
            : newClassInit(node->type->objType->c_str(), node->call.args,
                           node->loc);
    field->field.name = new std::string(node->call.name);
    field->field.isStatic = true;
    field->field.access = ACCESS_PUBLIC;
    field->field.hasExplicitAccess = true;
    return field;
  }
  return nullptr;
}

ASTNode *convertToClass(ASTNode *node, bool hasConstructor) {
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

  ASTNode *normalizedFields =
      normalizeEnumFields(enumFields, loc, hasConstructor);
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

            if (hasConstructor) {
              std::vector<ASTNode *> variants;
              collectEnumVariants(node->enums.fields, variants);
              for (ASTNode *variant : variants) {
                if (!variant)
                  continue;
                const char *variantName = nullptr;
                ASTNode *variantArgs = nullptr;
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
                for (ASTNode *arg = variantArgs; arg;
                     arg = arg->kind == AST_SEQ ? arg->seq.b : nullptr) {
                  ASTNode *current = arg->kind == AST_SEQ ? arg->seq.a : arg;
                  HIRNode *loweredArg = generate(current);
                  if (loweredArg)
                    args->push_back(loweredArg);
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