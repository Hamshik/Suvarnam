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
  if (node->kind == AST_NUM) {
    const auto &raw = node->as<ASTLiteral>().raw;
    if (raw.empty())
      return std::nullopt;
    int64_t value;
    const char *begin = raw.data();
    const char *end = begin + raw.size();
    auto [parsedEnd, error] = std::from_chars(begin, end, value);
    if (error == std::errc{} && parsedEnd == end)
      return value;
    return std::nullopt;
  }
  if (node->kind == AST_UNOP) {
    const auto &unop = node->as<ASTUnop>();
    if (unop.op == OP_POS || unop.op == OP_NEG) {
      const auto value = enumIntegerValue(unop.operand);
      if (!value)
        return std::nullopt;
      if (unop.op == OP_POS)
        return value;
      if (*value == std::numeric_limits<int64_t>::min())
        return std::nullopt;
      return -*value;
    }
  }
  if (node->kind != AST_BINOP)
    return std::nullopt;

  const auto &bin = node->as<ASTBinop>();
  const auto left = enumIntegerValue(bin.left);
  const auto right = enumIntegerValue(bin.right);
  if (!left || !right)
    return std::nullopt;

  int64_t value;
  switch (bin.op) {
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

const char *enumVariantName(ASTNode *variant) {
  if (!variant)
    return nullptr;
  if (variant->kind == AST_ENUM_WITH_ARGS_IDENT) {
    const auto &name = variant->as<ASTCall>().name;
    return name.empty() ? nullptr : name.c_str();
  }
  if (variant->kind == AST_ENUM_IDENT) {
    const auto &assign = variant->as<ASTAssign>();
    if (assign.lhs && assign.lhs->kind == AST_VAR) {
      const auto &name = assign.lhs->as<std::string>();
      return name.empty() ? nullptr : name.c_str();
    }
  }
  return nullptr;
}

bool checkEnumPayload(Semantic &semantic, ASTNode *variant) {
  const auto &call = variant->as<ASTCall>();
  for (ASTNode *argument : call.args) {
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
  const auto &enums = node->as<ASTEnum>();
  ASTNode *enumClass = enums.classNode;
  if (enums.isClass) {
    if (!enumClass || enumClass->kind != AST_CLASS ||
        enumClass->as<ASTClassDecl>().name != enumName) {
      panic(node->loc, SEM_OTHER_ERROR,
            "Enum class members must form a class declaration");
      return false;
    }
    if (ctx->sym.structExists(enumName) != SUCCESS) {
      ctx->sym.classDeclare((std::string&)enumName, enumClass);
    } else if (ctx->sym.structDefinition(enumName) != enumClass) {
      panic(node->loc, SEM_VAR_REDECL, enumName);
      return false;
    }
  } else if (ctx->sym.structExists(enumName) == SUCCESS) {
    panic(node->loc, SEM_VAR_REDECL, enumName);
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
      constructor->node_ptr->as<ASTFnDef>().otherInfo->isStatic) {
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
  const std::vector<ASTNode *> *args = variant->kind == AST_ENUM_WITH_ARGS_IDENT
                                           ? &variant->as<ASTCall>().args
                                           : nullptr;
  if (!constructor) {
    if (args && !args->empty()) {
      panic(variant->loc, SEM_CALL_UNDEF_FN, "init");
      return false;
    }
  } else {
    ASTNode *callNode = makeASTNode(AST_CALL);
    auto &call = callNode->as<ASTCall>();
    call.name = "init";
    if (args) call.args = *args;
    callNode->loc = variant->loc;
    if (!checkCallArguments(callNode, signature, constructor, 1))
      return false;
  }
  variant->type = enumType;
  return true;
}

SA::Type *Semantic::checkPlainEnumVariantValue(ASTNode *variant,
                                               const char *name,
                                               const std::string &enumName,
                                               EnumValueState &state) {
  auto &assign = variant->as<ASTAssign>();
  if (assign.rhs) {
    SA::Type *valueType = checkExpr(assign.rhs);
    if (!valueType || valueType->isPoisonTy())
      return valueType;

    variant->type = valueType;
    const auto explicitValue = enumIntegerValue(assign.rhs);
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
  assign.rhs = newNum(value.c_str(), state.type->base, variant->loc);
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

  const auto &enums = n->as<ASTEnum>();
  std::string enumName =
      enums.name && enums.name->kind == AST_VAR
          ? enums.name->as<std::string>()
          : "";
  if (enumName.empty()) {
    panic(n->loc, SEM_OTHER_ERROR, "Enum declaration has no name");
    return nullptr;
  }

  if (!registerEnumDeclaration(n, enumName))
    return nullptr;

  FnSymbol *constructor = nullptr;
  ResolvedSig constructorSig{};
  if (enums.isClass &&
      !checkEnumClassConstructor(enumName, constructor, constructorSig))
    return nullptr;

  auto *enumType = SA::currentArena().make<SA::Type>(&enumName, nullptr);
  n->type = type = enumType;

  std::unordered_set<std::string> seenVariants;
  EnumValueState valueState;
  valueState.type = SA::currentArena().make<SA::Type>(I32, nullptr);
  const std::vector<ASTNode *> emptyVariants;
  const std::vector<ASTNode *> &variants =
      enums.fields;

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

    if (enums.isClass) {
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

  if (ctx->sym.declareEnum(enumName, n) != SUCCESS)
    return nullptr;

  if (enums.isClass) {
    ASTNode *enumClass = enums.classNode;
    SA::Type *classType = nullptr;
    checkExpr(enumClass, classType);
  }

  return enumType;
}
