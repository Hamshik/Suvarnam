#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstddef>
#include <cstdlib>
#include <string.h>

void Semantic::resolveTargetType(ASTNode *n, SA::Type *&type) {
  auto &assignNode = n->as<ASTAssign>();
  ASTNode *lhs = assignNode.lhs;

  if (lhs->kind == AST_VAR) {
    const std::string &name = lhs->as<std::string>();
    if (assignNode.isDec) {
      if (!n->type)
        n->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
      type = n->type;
    } else {
      type = ctx->sym.lookup(name.c_str());
      lhs->ismut = ctx->sym.isMut(name.c_str());
    }
  }

  else if (lhs->kind == AST_UNOP && lhs->as<ASTUnop>().op == OP_DEREF) {
    if (assignNode.isDec) {
      panic(n->loc, SEM_ASSIGN_TARGET_NOT_VAR, "cannot declare through deref");
    }

    // Let your expression checker evaluate the full deref chain (e.g. **i2)
    SA::Type *resolved_lhs_type = checkExpr(lhs);
    if (resolved_lhs_type) {
      type = resolved_lhs_type; // This will correctly resolve to STRINGS
    } else {
      panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH,
            "Dereference target must resolve to a valid type");
    }
  }

  else if (lhs->kind == AST_INDEX) {
    idxAssign(n, lhs, type);
  } else if (lhs->kind == AST_MEMBER) {
    type = checkExpr(lhs);
  } else if (lhs->kind == AST_STATIC_MEMBER) {
    type = checkExpr(lhs);
  } else {
    panic(n->loc, SEM_ASSIGN_TARGET_NOT_VAR);
  }
}

// 4. MAIN ORCHESTRATOR
SA::Type *Semantic::assign(ASTNode *n, SA::Type *type) {
  auto &assignNode = n->as<ASTAssign>();
  SA::Type *lhs_t = nullptr;

  if (n->isglobal && !globalVarAllowed)
    panic(assignNode.lhs->loc, SEM_OTHER_ERROR,
          logfMsg("'@' variable '%s' is not allowed in this scope",
                   getSafeName(assignNode.lhs)));

  // Resolve target memory space type (Now correctly extracts STRINGS for *i1)
  resolveTargetType(n, lhs_t);

  if (!lhs_t)
    return nullptr;
  if (lhs_t->isPoisonTy()) {
    n->type = lhs_t;
    return n->type;
  }

  SemanticSymbolRecord *targetSymbol = nullptr;
  if (!assignNode.isDec && assignNode.lhs->kind == AST_VAR) {
    const std::string &lhsName = assignNode.lhs->as<std::string>();
    targetSymbol =
        assignNode.lhs->isglobal
            ? ctx->sym.getTopScope(lhsName.c_str())
            : ctx->sym.findSym(lhsName.c_str());
  }
  const bool dynamicDeclaration =
      assignNode.isDec && n->isDynamic;
  const bool dynamicReassignment =
      !assignNode.isDec &&
      assignNode.op == OP_ASSIGN && targetSymbol && targetSymbol->isAny;

  if (!dynamicDeclaration && !dynamicReassignment &&
      lhs_t->kind == SA::PRIMITIVE && Semantic::isNumeric(lhs_t->base)) {
    Semantic::forceNumericType(assignNode.rhs, lhs_t->base);
  }

  SA::Type *expectedType =
      (dynamicDeclaration || dynamicReassignment) ? nullptr : lhs_t;
  SA::Type *rhs_t = checkExpr(assignNode.rhs, expectedType);

  if (!lhs_t || !rhs_t)
    return nullptr;
  if (rhs_t->isPoisonTy()) {
    // Preserve the failed declaration in scope as a poison symbol. This keeps
    // every later use from producing a misleading "undeclared" cascade.
    if (assignNode.isDec && assignNode.lhs->kind == AST_VAR)
      processDecl(n, lhs_t, rhs_t);
    n->type = assignNode.lhs->type = rhs_t;
    return n->type;
  }

  const char *target_name = getSafeName(assignNode.lhs);

  if (assignNode.isDec) {
    processDecl(n, lhs_t, rhs_t);
  } else {

    if (!verifyExprPathIsMut(assignNode.lhs)) {
      ASTNode *target = getBaseVarNode(assignNode.lhs);
      const char *err_name =
          target && target->kind == AST_VAR
              ? target->as<std::string>().c_str()
              : getSafeName(assignNode.lhs);
      panic(target->loc, SEM_ASSIGN_IMMUTABLE, err_name);
    }

    if (lhs_t->kind == SA::PRIMITIVE && lhs_t->base == UNKNOWN) {
      panic(n->loc, SEM_VAR_UNDECL, target_name);
    }

    // Path B: Pointer Dereference modification (handles *, **, ***)
    else if (assignNode.lhs->kind == AST_UNOP &&
             assignNode.lhs->as<ASTUnop>().op == OP_DEREF) {
      ASTNode *base = getBaseVarNode(assignNode.lhs);
      bool inner_is_global = base ? base->isglobal : false;
      const char *base_var_name =
          (base && base->kind == AST_VAR && !base->as<std::string>().empty())
              ? base->as<std::string>().c_str()
              : target_name;

      // 1. Verify mutability of the root variable holding the pointer chain
      if (!ctx->sym.isMut(base_var_name)) {
        SA::Location target_loc = base ? base->loc : assignNode.lhs->loc;
        panic(target_loc, SEM_ASSIGN_IMMUTABLE, base_var_name);
      }

      // 2. Fall back to structural validation checking
      if (!Semantic::typesAreEqual(lhs_t, rhs_t)) {
        panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH, base_var_name);
      }
    }

    // Path C: Array element modification
    if (assignNode.lhs->kind == AST_INDEX) {
      SA::idxExpr *curr_idx = assignNode.lhs->as<ASTIndex>().idx;
      if (!curr_idx)
        panic(n->loc, INTERNAL_ERROR,
              "Array access missing index structure");

      while (curr_idx != nullptr) {
        if (!curr_idx->exprNode)
          panic(n->loc, INTERNAL_ERROR, "Empty expression node in index");
        SA::Type *itype = checkExpr(curr_idx->exprNode);
        if (!itype || (itype->base != I32 && itype->base != I64)) {
          panic(curr_idx->exprNode->loc, SEM_INDEX_NOT_INT,
                "List index must be an integer");
        }
        curr_idx = curr_idx->next;
      }
    }
  }

  if (dynamicReassignment) {
    targetSymbol->type = rhs_t;
    lhs_t = rhs_t;
  } else if (!validateAssign(n, lhs_t, rhs_t)) {
    assignNode.lhs->type = n->type;
    return n->type;
  }

  // Sync types down to AST layers cleanly
  n->type = assignNode.lhs->type = lhs_t;

  if (assignNode.isDec) {
    assignNode.lhs->ismut = n->ismut;
  }

  return lhs_t;
}
