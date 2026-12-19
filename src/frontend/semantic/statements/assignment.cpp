#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstddef>
#include <cstdlib>
#include <string.h>

void Semantic::resolveTargetType(ASTNode *n, SA::Type *&type) {
  ASTNode *lhs = n->assign.lhs;

  if (lhs->kind == AST_VAR) {
    const char *name = lhs->var ? lhs->var : lhs->var;
    if (n->assign.isDec) {
      if (!n->type)
        n->type = new SA::Type(UNKNOWN, NULL);
      type = n->type;
    } else {
      type = ctx->sym.lookup(name);
      lhs->ismut = ctx->sym.isMut(name);
    }
  }

  else if (lhs->kind == AST_UNOP && lhs->unop.op == OP_DEREF) {
    if (n->assign.isDec) {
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
    panic(n->loc, SEM_ASSIGN_TARGET_NOT_VAR, NULL);
  }
}

// 4. MAIN ORCHESTRATOR
SA::Type *Semantic::assign(ASTNode *n, SA::Type *type) {
  SA::Type *lhs_t = nullptr;

  if (n->isglobal && !globalVarAllowed)
    panic(n->assign.lhs->loc, SEM_OTHER_ERROR,
          logfMsg("'@' variable '%s' is not allowed in this scope",
                   getSafeName(n->assign.lhs)));

  // Resolve target memory space type (Now correctly extracts STRINGS for *i1)
  resolveTargetType(n, lhs_t);

  if (!lhs_t)
    return nullptr;
  if (lhs_t->isPoisonTy()) {
    n->type = lhs_t;
    return n->type;
  }

  SemanticSymbolRecord *targetSymbol = nullptr;
  if (!n->assign.isDec && n->assign.lhs->kind == AST_VAR) {
    targetSymbol =
        n->assign.lhs->isglobal
            ? ctx->sym.getTopScope(n->assign.lhs->var)
            : ctx->sym.findSym(n->assign.lhs->var);
  }
  const bool dynamicDeclaration =
      n->assign.isDec && n->isDynamic;
  const bool dynamicReassignment =
      nonStaticType && !n->assign.isDec &&
      n->assign.op == OP_ASSIGN && targetSymbol && targetSymbol->isAny;

  if (!dynamicDeclaration && !dynamicReassignment &&
      lhs_t->kind == SA::PRIMITIVE && Semantic::isNumeric(lhs_t->base)) {
    Semantic::forceNumericType(n->assign.rhs, lhs_t->base);
  }

  SA::Type *expectedType =
      (dynamicDeclaration || dynamicReassignment) ? nullptr : lhs_t;
  SA::Type *rhs_t = checkExpr(n->assign.rhs, expectedType);

  if (!lhs_t || !rhs_t)
    return nullptr;
  if (rhs_t->isPoisonTy()) {
    // Preserve the failed declaration in scope as a poison symbol. This keeps
    // every later use from producing a misleading "undeclared" cascade.
    if (n->assign.isDec && n->assign.lhs->kind == AST_VAR)
      processDecl(n, lhs_t, rhs_t);
    n->type = n->assign.lhs->type = rhs_t;
    return n->type;
  }

  const char *target_name = getSafeName(n->assign.lhs);

  if (n->assign.isDec) {
    processDecl(n, lhs_t, rhs_t);
  } else {

    if (!verifyExprPathIsMut(n->assign.lhs)) {
      ASTNode *target = getBaseVarNode(n->assign.lhs);
      const char *target_name =
          target ? target->var : getSafeName(n->assign.lhs);
      panic(target->loc, SEM_ASSIGN_IMMUTABLE, target_name);
    }

    if (lhs_t->kind == SA::PRIMITIVE && lhs_t->base == UNKNOWN) {
      panic(n->loc, SEM_VAR_UNDECL, target_name);
    }

    // Path B: Pointer Dereference modification (handles *, **, ***)
    else if (n->assign.lhs->kind == AST_UNOP &&
             n->assign.lhs->unop.op == OP_DEREF) {
      ASTNode *base = getBaseVarNode(n->assign.lhs);
      bool inner_is_global = base ? base->isglobal : false;
      const char *base_var_name = (base && base->var) ? base->var : target_name;

      // 1. Verify mutability of the root variable holding the pointer chain
      if (!ctx->sym.isMut(base_var_name)) {
        SA::Location target_loc = base ? base->loc : n->assign.lhs->loc;
        panic(target_loc, SEM_ASSIGN_IMMUTABLE, base_var_name);
      }

      // 2. Fall back to structural validation checking
      if (!Semantic::typesAreEqual(lhs_t, rhs_t)) {
        panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH, base_var_name);
      }
    }

    // Path C: Array element modification
    if (n->assign.lhs->kind == AST_INDEX) {
      SA::idxExpr *curr_idx = n->assign.lhs->index.idx;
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
    n->assign.lhs->type = n->type;
    return n->type;
  }

  // Sync types down to AST layers cleanly
  n->type = n->assign.lhs->type = lhs_t;

  if (n->assign.isDec) {
    n->assign.lhs->ismut = n->ismut;
  }

  return lhs_t;
}
