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
    const auto &list = n->as<ASTList>();
    {
      for (ASTNode *elem : list.elements) {
        resloveNestedNumeric(elem, t->inner);
      }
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
    return getBaseVarNode(n->as<ASTMember>().target);
  if (n->kind == AST_UNOP && n->as<ASTUnop>().op == OP_DEREF)
    return getBaseVarNode(n->as<ASTUnop>().operand);
  if (n->kind == AST_INDEX)
    return getBaseVarNode(n->as<ASTIndex>().target);
  return nullptr;
}

// Helper to safely extract a variable name from raw variables or deref pointers
const char *Semantic::getSafeName(ASTNode *lhs) {
  ASTNode *base = getBaseVarNode(lhs);
  if (base && base->kind == AST_VAR && !base->as<std::string>().empty())
    return base->as<std::string>().c_str();

  return lhs && lhs->kind == AST_UNOP && lhs->as<ASTUnop>().op == OP_DEREF
             ? "ptr_target"
             : "unknown";
}

// 2. RESPONSIBILITY: Handle SA::Type Inference and Symbol Registration
void Semantic::processDecl(ASTNode *n, SA::Type *&lhs_t, SA::Type *rhs_t) {
  auto &assignNode = n->as<ASTAssign>();
  ASTNode *rhs = assignNode.rhs;
  if (rhs && rhs->kind == AST_NEW && rhs->as<ASTNewExpr>().isMutable)
    n->ismut = true;
  const char *var_name = getSafeName(assignNode.lhs);
  const bool declaredAny =
      n->type && n->type->kind == SA::PRIMITIVE && n->type->base == ANY;
  n->isDynamic =
      n->type &&
      n->type->kind == SA::PRIMITIVE &&
      n->type->base == ANY;

  if (assignNode.isDec &&
      (!lhs_t || (lhs_t->kind == SA::PRIMITIVE && lhs_t->base == UNKNOWN))) {
    lhs_t = rhs_t;
  } else if (assignNode.isDec && declaredAny &&
             !(rhs_t->kind == SA::PRIMITIVE && rhs_t->base == ANY)) {
    lhs_t = rhs_t;
  } else if (assignNode.isDec && lhs_t &&
             lhs_t->kind == SA::PRIMITIVE && lhs_t->base == ANY) {
    lhs_t = rhs_t;
  }

  if (n->kind == AST_STR && !n->type)
    n->type = SA::currentArena().make<SA::Type>(STRINGS, nullptr);
  if (n->kind == AST_CHAR && !n->type)
    n->type = SA::currentArena().make<SA::Type>(CHARACTER, nullptr);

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
    const std::string &varName = n->as<std::string>();
    symbol =
        n->isglobal ? ctx->sym.getTopScope(varName.c_str())
                    : ctx->sym.findSym(varName.c_str());
    // Look up the symbol definition record from the Symbol Table
    // (Replace 'getTopScope' or your local scope lookup as needed)
    if (symbol) {
      return symbol->is_mutable;
    }
    // If it's a local variable node, check its AST node flag directly
    return n->ismut;
  }

  if (n->kind == AST_MEMBER) {
    const auto &member = n->as<ASTMember>();
    if (member.is_static)
      return member.is_mutable;

    ASTNode *target = member.target;
    const bool isMutableReceiver =
        !currClass.empty() && !currFnStatic && target &&
        target->kind == AST_VAR && target->as<std::string>() == "self";
    return member.is_mutable &&
           (isMutableReceiver || verifyExprPathIsMut(target));
  }

  if (n->kind == AST_STATIC_MEMBER)
    return n->as<ASTStaticMember>().is_mutable;

  // Dereference Case: e.g., *i1, **i2, ***i3
  if (n->kind == AST_UNOP && n->as<ASTUnop>().op == OP_DEREF) {
    const auto &unop = n->as<ASTUnop>();
    // 🎯 RUST RULE: To write through a pointer (*i = x),
    // the POINTER TYPE LAYER itself must be a mutable pointer type.
    // Check if the inner operand's type structure is marked mutable.
    if (unop.operand && unop.operand->type) {
      if (unop.operand->type->base == PTR && unop.operand->kind == AST_VAR &&
          !unop.operand->as<std::string>().empty()) {
        const std::string &opName = unop.operand->as<std::string>();
        unop.operand->ismut =
            n->isglobal
                ? ctx->sym.getTopScope(opName.c_str())->is_mutable
                : ctx->sym.findSym(opName.c_str())->is_mutable;
        n->type->ismut = unop.operand->ismut;
        return unop.operand->ismut;
      }
    }
    // Recurse down to ensure the base pointer container path is valid
    return verifyExprPathIsMut(unop.operand);
  }

  // Array Index Case: e.g., arr[0]
  if (n->kind == AST_INDEX) {
    return verifyExprPathIsMut(n->as<ASTIndex>().target);
  }

  return false;
}

// 3. RESPONSIBILITY: Final SA::Type & Pointer Consistency
bool Semantic::validateAssign(ASTNode *n, SA::Type *lhs_t, SA::Type *rhs_t) {
  auto &assignNode = n->as<ASTAssign>();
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
    panic(assignNode.rhs->loc, SEM_ASSIGN_TYPE_MISMATCH,
          getSafeName(assignNode.lhs));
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
        if (assignNode.isDec && l_curr->size == 0) {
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
