#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstddef>
#include <cstdlib>
#include <string.h>

void Semantic::resloveNestedNumeric(ASTNode *n, SA::Type *t) {
  if (!n || !t)
    return;
  if (n->kind == AST_NUM) {
    n->type = t; // Force literal to match target width
    return;
  }
  if (n->kind == AST_LIST && t->kind == SA::PRIMITIVE && t->base == LIST) {
    for (ASTNode *curr = n->list.elements; curr;) {
      ASTNode *elem = (curr->kind == AST_SEQ) ? curr->seq.a : curr;
      resloveNestedNumeric(elem, t->inner);
      curr = (curr->kind == AST_SEQ) ? curr->seq.b : nullptr;
    }
  }
}

// Helper to find the base variable node at the bottom of derefs or indices
ASTNode *Semantic::getBaseVarNode(ASTNode *n) {
  if (!n)
    return nullptr;
  if (n->kind == AST_VAR)
    return n;
  if (n->kind == AST_MEMBER)
    return getBaseVarNode(n->member.target);
  if (n->kind == AST_UNOP && n->unop.op == OP_DEREF)
    return getBaseVarNode(n->unop.operand);
  if (n->kind == AST_INDEX)
    return getBaseVarNode(n->index.target);
  return nullptr;
}

// Helper to safely extract a variable name from raw variables or deref pointers
const char *Semantic::getSafeName(ASTNode *lhs) {
  ASTNode *base = getBaseVarNode(lhs);
  if (base && base->var)
    return base->var;

  return lhs && lhs->kind == AST_UNOP && lhs->unop.op == OP_DEREF ? "ptr_target"
                                                                  : "unknown";
}

// 2. RESPONSIBILITY: Handle SA::Type Inference and Symbol Registration
void Semantic::processDecl(ASTNode *n, SA::Type *&lhs_t, SA::Type *rhs_t) {
  ASTNode *rhs = n->assign.rhs;
  if (rhs && rhs->kind == AST_NEW && rhs->newExpr.isMutable)
    n->ismut = true;
  const char *var_name = getSafeName(n->assign.lhs);
  const bool declaredAny =
      n->type && n->type->kind == SA::PRIMITIVE && n->type->base == ANY;
  n->isDynamic =
      nonStaticType && n->type &&
      n->type->kind == SA::PRIMITIVE &&
      n->type->base == ANY;

  if (n->assign.isDec &&
      (!lhs_t || (lhs_t->kind == SA::PRIMITIVE && lhs_t->base == UNKNOWN))) {
    lhs_t = rhs_t;
  } else if (n->assign.isDec && declaredAny &&
             !(rhs_t->kind == SA::PRIMITIVE && rhs_t->base == ANY)) {
    lhs_t = rhs_t;
  } else if (n->assign.isDec && nonStaticType && lhs_t &&
             lhs_t->kind == SA::PRIMITIVE && lhs_t->base == ANY) {
    lhs_t = rhs_t;
  }

  if (n->kind == AST_STR && !n->type)
    n->type = new SA::Type(STRINGS, NULL);
  if (n->kind == AST_CHAR && !n->type)
    n->type = new SA::Type(CHARACTER, NULL);

  if (lhs_t->kind == SA::PRIMITIVE && lhs_t->base != UNKNOWN &&
      Semantic::isNumeric(lhs_t->base) && rhs && rhs->kind == AST_NUM) {
    if (!Semantic::literalFitsType(rhs, lhs_t->base) ||
        (Semantic::isSignedNumeric(rhs_t->base) &&
         Semantic::isUnsignedNumeric(lhs_t->base))) {
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("numeric literal does not fit the type of '%s'",
                     var_name));
    }
    rhs_t = rhs->type = lhs_t;
  }

  resloveNestedNumeric(rhs, lhs_t);

  bool isreloved =
      ctx->sym.declare(var_name, &n->isglobal, lhs_t, n, n->ismut);

  if (!isreloved && !n->isglobal)
    panic(n->loc, SEM_VAR_REDECL, var_name);

}

bool Semantic::verifyExprPathIsMut(ASTNode *n) {
  if (!n)
    return false;

  SemanticSymbolRecord *symbol;

  // Base Case: If we hit a raw variable container
  if (n->kind == AST_VAR) {
    symbol =
        n->isglobal ? ctx->sym.getTopScope(n->var) : ctx->sym.findSym(n->var);
    // Look up the symbol definition record from the Symbol Table
    // (Replace 'getTopScope' or your local scope lookup as needed)
    if (symbol) {
      return symbol->is_mutable;
    }
    // If it's a local variable node, check its AST node flag directly
    return n->ismut;
  }

  if (n->kind == AST_MEMBER) {
    if (n->member.is_static)
      return n->member.is_mutable;

    ASTNode *target = n->member.target;
    const bool isMutableReceiver =
        !currClass.empty() && !currFnStatic && target &&
        target->kind == AST_VAR && target->var &&
        strcmp(target->var, "self") == 0;
    return n->member.is_mutable &&
           (isMutableReceiver || verifyExprPathIsMut(target));
  }

  if (n->kind == AST_STATIC_MEMBER)
    return n->staticMember.is_mutable;

  // Dereference Case: e.g., *i1, **i2, ***i3
  if (n->kind == AST_UNOP && n->unop.op == OP_DEREF) {
    // 🎯 RUST RULE: To write through a pointer (*i = x),
    // the POINTER TYPE LAYER itself must be a mutable pointer type.
    // Check if the inner operand's type structure is marked mutable.
    if (n->unop.operand && n->unop.operand->type) {
      if (n->unop.operand->type->base == PTR && n->unop.operand->var && n->unop.operand->kind == AST_VAR) {
        n->unop.operand->ismut =
            n->isglobal
                ? ctx->sym.getTopScope(n->unop.operand->var)->is_mutable
                : ctx->sym.findSym(n->unop.operand->var)->is_mutable;
        n->type->ismut = n->unop.operand->ismut;
        return n->unop.operand->ismut;
      }
    }
    // Recurse down to ensure the base pointer container path is valid
    return verifyExprPathIsMut(n->unop.operand);
  }

  // Array Index Case: e.g., arr[0]
  if (n->kind == AST_INDEX) {
    return verifyExprPathIsMut(n->index.target);
  }

  return false;
}

// 3. RESPONSIBILITY: Final SA::Type & Pointer Consistency
bool Semantic::validateAssign(ASTNode *n, SA::Type *lhs_t, SA::Type *rhs_t) {
  if (!lhs_t || !rhs_t)
    return false;
  if (lhs_t->isPoisonTy() || rhs_t->isPoisonTy())
    return true;

  if (lhs_t == rhs_t)
    return true;

  bool isnum = lhs_t->kind == SA::PRIMITIVE &&
               rhs_t->kind == SA::PRIMITIVE &&
               (isNumeric(lhs_t->base) && isNumeric(rhs_t->base) ||
                rhs_t->base == CHARACTER && lhs_t->base == CHARACTER);

  // Structural type validation
  if (!typesAreEqual(lhs_t, rhs_t) && !isnum) {
    panic(n->assign.rhs->loc, SEM_ASSIGN_TYPE_MISMATCH,
          getSafeName(n->assign.lhs));
    n->type = SA::Type::poison();
    return false;
  }

  // Double verification step for raw pointer mappings
  else if (lhs_t && lhs_t->base == PTR && rhs_t && rhs_t->base == PTR) {
    if (!typesAreEqual(lhs_t->inner, rhs_t->inner)) {
      panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH, "Pointer target type mismatch");
      n->type = SA::Type::poison();
      return false;
    }
  }

  if (lhs_t->kind == SA::PRIMITIVE && rhs_t->kind == SA::PRIMITIVE &&
      lhs_t->base == LIST && rhs_t->base == LIST) {
    SA::Type *l_curr = lhs_t;
    SA::Type *r_curr = rhs_t;

    while (l_curr->base == LIST && r_curr->base == LIST) {
      if (l_curr->size != r_curr->size) {
        if (n->assign.isDec && l_curr->size == 0) {
          l_curr->size = r_curr->size;
        } else {
          panic(n->loc, SEM_LIST_SIZE_MISMATCH, "Dimension size mismatch");
          n->type = SA::Type::poison();
          return false;
        }
      }
      l_curr = l_curr->inner;
      r_curr = r_curr->inner;
      if (!l_curr || !r_curr)
        break;
    }

    if (!l_curr || !r_curr || l_curr->base != r_curr->base) {
      panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH,
            "Cannot assign nested list to a list of different dimensions");
      n->type = SA::Type::poison();
      return false;
    }
  }
  return true;
}

// 1. FIXED RESPONSIBILITY: Safely look up exactly what container type LHS is
// targeting
