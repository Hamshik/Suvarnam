#include "semantic/semantic.hpp"
#include "shared/structs.h"
#include "utils/error_handler/error.h"
#include "SymbolTable/SymbolTableInternal.hpp"


SA::TypedVal ast_eval(ASTNode *node) ;

SA::Type *Semantic::checkForLoop(ASTNode *n, SA::Type *type) {
  auto &fornode = n->as<ASTFor>();
  // 1. Check the iterable expression
  SA::Type *iterable_type = checkExpr(fornode.iterable);
  if (!iterable_type || iterable_type->isPoisonTy())
    return iterable_type;

  // Ensure the iterable is a RANGE or LIST type
  if (!iterable_type ||
      (iterable_type->base != RANGE && iterable_type->base != LIST)) {
    panic(n->loc, SEM_OTHER_ERROR,
          "for-loop iterable must be a range or a list");
    return nullptr;
  }

  if (fornode.isVarMut &&
      !verifyExprPathIsMut(fornode.iterable)) {
    panic(fornode.iterable->loc, SEM_ASSIGN_IMMUTABLE,
          getSafeName(fornode.iterable));
    return nullptr;
  }

  // The type of the iterator variable is the inner type of the iterable
  SA::Type *iterator_var_type = iterable_type->inner;
  if (!iterator_var_type) {
    panic(n->loc, INTERNAL_ERROR, "Iterable inner type is null");
    return nullptr;
  }

  // Range iterables must be numeric, but List iterables can contain any type.
  if (iterable_type->base == RANGE && !Semantic::isNumeric(iterator_var_type->base)) {
    panic(n->loc, SEM_OTHER_ERROR,
          "range iterable must produce a numeric type");
    return nullptr;
  }

  // 2. Push a new scope for the loop variable
  ctx->sym.push();

  // 3. Declare the iterator variable in the new scope
  if (!fornode.iterator_var_name.empty() &&
      !ctx->sym.declare(fornode.iterator_var_name.c_str(), &n->isglobal,
                          iterable_type->inner, fornode.iterable,
                          fornode.isVarMut)) {
    panic(n->loc, SEM_VAR_REDECL, fornode.iterator_var_name);
  }

  // 4. Check the loop body
  inLoop++;
  checkExpr(fornode.body);
  inLoop--;

  // 5. Pop the scope
  ctx->sym.pop();
  return nullptr;
}

SA::Type *Semantic::checkRange(ASTNode *n, SA::Type *type) {
  auto &range = n->as<ASTRange>();
  // Check start, end, and step expressions
  SA::Type *start_t = checkExpr(range.start);
  if (!start_t || start_t->isPoisonTy())
    return start_t;
  SA::Type *end_t = checkExpr(range.end);
  if (!end_t || end_t->isPoisonTy())
    return end_t;
  SA::Type *step_t = nullptr;

  if (!Semantic::isNumeric(start_t->base)) {
    panic(range.start->loc, SEM_NUMOP_NEEDS_NUM,
          "Range start must be numeric");
    return nullptr;
  }
  if (!Semantic::isNumeric(end_t->base)) {
    panic(range.end->loc, SEM_NUMOP_NEEDS_NUM, "Range end must be numeric");
    return nullptr;
  }

  // Promote types for start and end
  DataTypes promoted_base_type = Semantic::promote(start_t->base, end_t->base);

  // Force numeric type for start and end to the promoted type
  Semantic::forceNumericType(range.start, promoted_base_type);
  Semantic::forceNumericType(range.end, promoted_base_type);

  if (range.step) {
    step_t = checkExpr(range.step);
    if (!step_t || step_t->isPoisonTy())
      return step_t;
    
    if (!Semantic::isNumeric(step_t->base)) {
      panic(range.step->loc, SEM_NUMOP_NEEDS_NUM,
            "Range step must be numeric");
      return nullptr;
    }
    // Promote step type with the already promoted base type
    promoted_base_type = Semantic::promote(promoted_base_type, step_t->base);
    Semantic::forceNumericType(range.step, promoted_base_type);
  }

  // The type of the range itself is a RANGE with the promoted numeric type as
  // its inner type
  n->type = SA::currentArena().make<SA::Type>(RANGE, SA::currentArena().make<SA::Type>(promoted_base_type, nullptr));
  return n->type;
}

SA::Type *Semantic::checkWhileLoop(ASTNode *n, SA::Type *type) {
  auto &whilenode = n->as<ASTWhile>();
  SA::Type *ct = checkExpr(whilenode.cond);
  if (!ct || ct->isPoisonTy())
    return ct;
  if (ct->base != BOOL)
    panic(n->loc, SEM_OTHER_ERROR, "while condition must be boolean");

  inLoop++;
  checkExpr(whilenode.body);
  checkExpr(whilenode.expr);
  inLoop--;

  return nullptr;
}

SA::Type *Semantic::checkUncondBranch(ASTNode *n, SA::Type *type) {
  if (inLoop <= 0) {
    panic(n->loc, SEM_OTHER_ERROR,
          n->kind == AST_BREAK ? "break statement outside of a loop"
                               : "continue statement outside of a loop");
  }
  return nullptr;
}
