#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <string>
#include <unordered_set>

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

  ctx->sym.classDeclare(enumName, n);

  auto *enumType = new SA::Type(&enumName, nullptr);
  n->type = type = enumType;

  std::unordered_set<std::string> seenVariants;
  bool requiresExplicitValue = false;
  for (ASTNode *entry = n->enums.fields; entry;
       entry = entry->kind == AST_SEQ ? entry->seq.b : nullptr) {
    ASTNode *variant = entry->kind == AST_SEQ ? entry->seq.a : entry;
    if (!variant)
      continue;

    const bool hasArgs = variant->kind == AST_ENUM_WITH_ARGS_IDENT;
    const char *variantName = nullptr;
    if (hasArgs) {
      variantName = variant->call.name;
    } else if (variant->kind == AST_ENUM_IDENT && variant->assign.lhs &&
               variant->assign.lhs->kind == AST_VAR) {
      variantName = variant->assign.lhs->var;
    }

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

    if (hasArgs) {
      for (ASTNode *argEntry = variant->call.args; argEntry;
           argEntry = argEntry->kind == AST_SEQ ? argEntry->seq.b : nullptr) {
        ASTNode *arg =
            argEntry->kind == AST_SEQ ? argEntry->seq.a : argEntry;
        if (!arg)
          continue;
        SA::Type *argType = checkExpr(arg);
        if (!argType || argType->isPoisonTy())
          return SA::Type::poison();
      }
    } else if (variant->assign.rhs) {
      SA::Type *valueType = checkExpr(variant->assign.rhs);
      if (!valueType || valueType->isPoisonTy())
        return SA::Type::poison();

      const bool numeric = valueType->kind == SA::PRIMITIVE &&
                           isNumeric(valueType->base);
      const bool string = valueType->kind == SA::PRIMITIVE &&
                          valueType->base == STRINGS;
      if (!numeric && !string) {
        panic(variant->assign.rhs->loc, SEM_OTHER_ERROR,
              "Enum values must be numeric or strings");
        return nullptr;
      }
      requiresExplicitValue = !numeric;
    } else if (requiresExplicitValue) {
      panic(variant->loc, SEM_OTHER_ERROR,
            logfMsg("Enum variant '%s' in '%s' needs an explicit value",
                    variantName, enumName.c_str()));
      return nullptr;
    }

    variant->type = enumType;
  }

  return enumType;
}
