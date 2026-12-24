#include "ast/ast.h"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <charconv>
#include <limits>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

std::optional<int64_t> enumIntegerValue(ASTNode *node) {
  if (!node)
    return std::nullopt;
  if (node->kind == AST_NUM && node->literal.raw) {
    int64_t value;
    const char *end = node->literal.raw + std::char_traits<char>::length(
                                               node->literal.raw);
    auto [parsedEnd, error] =
        std::from_chars(node->literal.raw, end, value);
    if (error == std::errc{} && parsedEnd == end)
      return value;
    return std::nullopt;
  }
  if (node->kind == AST_UNOP &&
      (node->unop.op == OP_POS || node->unop.op == OP_NEG)) {
    const auto value = enumIntegerValue(node->unop.operand);
    if (!value)
      return std::nullopt;
    if (node->unop.op == OP_POS)
      return value;
    if (*value == std::numeric_limits<int64_t>::min())
      return std::nullopt;
    return -*value;
  }
  if (node->kind != AST_BINOP)
    return std::nullopt;

  const auto left = enumIntegerValue(node->bin.left);
  const auto right = enumIntegerValue(node->bin.right);
  if (!left || !right)
    return std::nullopt;

  int64_t value;
  switch (node->bin.op) {
  case OP_ADD:
    if (!__builtin_add_overflow(*left, *right, &value))
      return value;
    break;
  case OP_SUB:
    if (!__builtin_sub_overflow(*left, *right, &value))
      return value;
    break;
  case OP_MUL:
    if (!__builtin_mul_overflow(*left, *right, &value))
      return value;
    break;
  case OP_DIV:
    if (*right && !(*left == std::numeric_limits<int64_t>::min() &&
                    *right == -1))
      return *left / *right;
    break;
  case OP_MOD:
    if (*right && !(*left == std::numeric_limits<int64_t>::min() &&
                    *right == -1))
      return *left % *right;
    break;
  default:
    break;
  }
  return std::nullopt;
}

void collectEnumVariants(ASTNode *node, std::vector<ASTNode *> &variants) {
  if (!node)
    return;
  if (node->kind == AST_SEQ) {
    collectEnumVariants(node->seq.a, variants);
    collectEnumVariants(node->seq.b, variants);
  } else {
    variants.push_back(node);
  }
}

const char *enumVariantName(ASTNode *variant) {
  if (!variant)
    return nullptr;
  if (variant->kind == AST_ENUM_WITH_ARGS_IDENT)
    return variant->call.name;
  if (variant->kind == AST_ENUM_IDENT && variant->assign.lhs &&
      variant->assign.lhs->kind == AST_VAR)
    return variant->assign.lhs->var;
  return nullptr;
}

bool checkEnumPayload(Semantic &semantic, ASTNode *variant) {
  for (ASTNode *entry = variant->call.args; entry;
       entry = entry->kind == AST_SEQ ? entry->seq.b : nullptr) {
    ASTNode *argument = entry->kind == AST_SEQ ? entry->seq.a : entry;
    if (!argument)
      continue;
    SA::Type *argumentType = semantic.checkExpr(argument);
    if (!argumentType || argumentType->isPoisonTy())
      return false;
  }
  return true;
}

} // namespace

bool Semantic::registerEnumDeclaration(ASTNode *node,
                                       const std::string &enumName) {
  ASTNode *enumClass = node->enums.classNode;
  if (node->enums.isClass) {
    if (!enumClass || enumClass->kind != AST_CLASS ||
        !enumClass->classDecl.name ||
        enumName != enumClass->classDecl.name) {
      panic(node->loc, SEM_OTHER_ERROR,
            "Enum class members must form a class declaration");
      return false;
    }
    if (ctx->sym.structExists(enumName) != SUCCESS) {
      ctx->sym.classDeclare((std::string&)enumName, enumClass);
    } else if (ctx->sym.structDefinition(enumName) != enumClass) {
      panic(node->loc, SEM_VAR_REDECL, enumName.c_str());
      return false;
    }
  } else if (ctx->sym.structExists(enumName) == SUCCESS) {
    panic(node->loc, SEM_VAR_REDECL, enumName.c_str());
    return false;
  }
  return true;
}

bool Semantic::checkEnumClassConstructor(const std::string &enumName,
                                         FnSymbol *&constructor,
                                         ResolvedSig &signature) {
  const std::string constructorName = enumName + "::init";
  constructor = ctx->sym.fnFind(constructorName.c_str());
  if (!constructor)
    return true;
  if (!constructor->node_ptr || constructor->node_ptr->kind != AST_FN ||
      constructor->node_ptr->fn_def.isStatic) {
    panic(constructor->node_ptr ? constructor->node_ptr->loc
                                : SA::Location{},
          SEM_OTHER_ERROR,
          "An enum class constructor must be an instance method");
    return false;
  }
  signature = getCallSig(constructorName.c_str());
  if (!signature.exists || signature.paramCount == 0) {
    panic(constructor->node_ptr->loc, INTERNAL_ERROR,
          "Enum class constructor signature is missing its instance "
          "parameter");
    return false;
  }
  --signature.paramCount;
  return true;
}

bool Semantic::checkEnumClassVariant(ASTNode *variant, SA::Type *enumType,
                                     FnSymbol *constructor,
                                     const ResolvedSig &signature) {
  ASTNode *args = variant->kind == AST_ENUM_WITH_ARGS_IDENT
                      ? variant->call.args
                      : nullptr;
  if (!constructor) {
    if (args) {
      panic(variant->loc, SEM_CALL_UNDEF_FN, "init");
      return false;
    }
  } else {
    std::string callName = "init";
    ASTNode callNode{};
    callNode.kind = AST_CALL;
    callNode.call.name = callName.data();
    callNode.call.args = args;
    callNode.loc = variant->loc;
    if (!checkCallArguments(&callNode, signature, constructor, 1))
      return false;
  }
  variant->type = enumType;
  return true;
}

SA::Type *Semantic::checkPlainEnumVariantValue(ASTNode *variant,
                                               const char *name,
                                               const std::string &enumName,
                                               EnumValueState &state) {
  if (variant->assign.rhs) {
    SA::Type *valueType = checkExpr(variant->assign.rhs);
    if (!valueType || valueType->isPoisonTy())
      return valueType;

    variant->type = valueType;
    const auto explicitValue = enumIntegerValue(variant->assign.rhs);
    if (valueType->kind == SA::PRIMITIVE && isInt(valueType->base) &&
        explicitValue &&
        *explicitValue != std::numeric_limits<int64_t>::max()) {
      state.type = valueType;
      state.hasNextValue = true;
      state.nextValue = *explicitValue + 1;
    } else {
      state.hasNextValue = false;
    }
    return variant->type;
  }

  if (!state.hasNextValue) {
    panic(variant->loc, SEM_OTHER_ERROR,
          logfMsg("Enum variant '%s' in '%s' needs an explicit value",
                  name, enumName.c_str()));
    return nullptr;
  }

  const std::string value = std::to_string(state.nextValue);
  variant->assign.rhs = newNum(value.c_str(), state.type->base, variant->loc);
  variant->type = state.type;
  if (state.nextValue == std::numeric_limits<int64_t>::max())
    state.hasNextValue = false;
  else
    ++state.nextValue;
  return variant->type;
}

SA::Type *Semantic::checkEnum(ASTNode *n, SA::Type *&type) {
  if (!n || n->kind != AST_ENUM)
    return SA::Type::poison();

  std::string enumName =
      n->enums.name && n->enums.name->kind == AST_VAR && n->enums.name->var
          ? n->enums.name->var
          : "";
  if (enumName.empty()) {
    panic(n->loc, SEM_OTHER_ERROR, "Enum declaration has no name");
    return nullptr;
  }

  if (!registerEnumDeclaration(n, enumName))
    return nullptr;

  FnSymbol *constructor = nullptr;
  ResolvedSig constructorSig{};
  if (n->enums.isClass &&
      !checkEnumClassConstructor(enumName, constructor, constructorSig))
    return nullptr;

  auto *enumType = new SA::Type(&enumName, nullptr);
  n->type = type = enumType;

  std::unordered_set<std::string> seenVariants;
  EnumValueState valueState;
  valueState.type = new SA::Type(I32, nullptr);
  std::vector<ASTNode *> variants;
  collectEnumVariants(n->enums.fields, variants);

  for (ASTNode *variant : variants) {
    const bool hasArgs = variant->kind == AST_ENUM_WITH_ARGS_IDENT;
    const char *variantName = enumVariantName(variant);

    if (!variantName || !*variantName) {
      panic(variant->loc, SEM_OTHER_ERROR, "Invalid enum variant");
      return nullptr;
    }
    if (!seenVariants.insert(variantName).second) {
      panic(variant->loc, SEM_VAR_REDECL,
            logfMsg("Duplicate enum variant '%s' in '%s'", variantName,
                    enumName.c_str()));
      return nullptr;
    }

    if (n->enums.isClass) {
      if (!checkEnumClassVariant(variant, enumType, constructor,
                                 constructorSig))
        return nullptr;
    } else if (hasArgs) {
      if (!checkEnumPayload(*this, variant))
        return SA::Type::poison();
      variant->type = enumType;
      valueState.hasNextValue = false;
    } else {
      SA::Type *variantType =
          checkPlainEnumVariantValue(variant, variantName, enumName,
                                     valueState);
      if (!variantType || variantType->isPoisonTy())
        return variantType;
    }
  }

  if (!n->enums.isClass && ctx->sym.declareEnum(enumName, n) != SUCCESS)
    return nullptr;

  if (n->enums.isClass) {
    ASTNode *enumClass = n->enums.classNode;
    SA::Type *classType = nullptr;
    checkExpr(enumClass, classType);
  }

  return enumType;
}
