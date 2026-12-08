
#include "SymbolTable/SymbolTableInternal.hpp"
#include "ast/ast.h"
#include "frontend/semantic/semantic.hpp"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

SA::Type *Semantic::handleVar(ASTNode *n, SA::Type *&type) {
  SemanticSymbolRecord *symbol =
      n->isglobal ? ctx->sym.getTopScope(n->var) : ctx->sym.findSym(n->var);
  if (!n->isglobal && symbol && symbol->isGlobal)
    n->isglobal = true;

  if (n->type->base == UNKNOWN) {
    n->type = symbol ? symbol->type : nullptr;
  }

  exitcode_t exit_code = ctx->sym.exists(n);

  switch (exit_code) {
  case NOT_DECLARED:
    if (currFnStatic && !currClass.empty() && strcmp(n->var, "self") == 0) {
      panic(n->loc, SEM_OTHER_ERROR,
            "'self' cannot be used in a static method");
      return nullptr;
    }
    if (!currClass.empty() && ctx->sym.staticField(currClass, n->var)) {
      ASTNode *fieldAccess = newStaticMember(currClass.c_str(), n->var, n->loc);
      SA::Type *inferredType = n->type;
      *n = *fieldAccess;
      n->type = inferredType;
      free(fieldAccess);
      return checkStaticMember(n);
    }
    if (!currClass.empty() && ctx->sym.structField(currClass, n->var)) {
      if (currFnStatic) {
        panic(n->loc, SEM_OTHER_ERROR,
              "Static methods cannot access instance fields without an object");
        return nullptr;
      }
      char *fieldName = strdup(n->var);
      free(n->var);
      ASTNode *fieldAccess =
          newMember(newVar("self", UNKNOWN, n->loc), fieldName, n->loc);
      free(fieldName);
      SA::Type *inferredType = n->type;
      *n = *fieldAccess;
      n->type = inferredType;
      free(fieldAccess);
      return checkStructMember(n);
    }
    if (ctx->sym.structExists(n->var) != SUCCESS)
      panic(n->loc, SEM_VAR_UNDECL, n->var);

    return nullptr;

  case TYPE_MISMATCH:
    if (!nonStaticType || !symbol || !symbol->isAny)
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("variable type mismatch: %s", n->var));
    else
      return type;
    n->type = SA::Type::poison();
    return n->type;

  case NOT_DEC_AT_GLOB_SCOPE:
    panic(n->loc, SEM_OTHER_ERROR,
          logfMsg("variable is not declared at global scope: %s", n->var));
    n->type = SA::Type::poison();
    return n->type;
  case SUCCESS:
  default:
    break;
  }
  return n->type;
}
namespace {
const SemanticTypeState *
findTypeState(const std::vector<SemanticTypeState> &states,
              const SemanticSymbolRecord *symbol) {
  for (const SemanticTypeState &state : states) {
    if (state.symbol == symbol)
      return &state;
  }
  return nullptr;
}

bool sameBranchType(const SA::Type *left, const SA::Type *right) {
  if (left == right)
    return true;
  if (!left || !right || left->kind != right->kind)
    return false;
  if (left->kind == SA::USER_DEFINED) {
    return left->objType && right->objType &&
           *left->objType == *right->objType &&
           sameBranchType(left->inner, right->inner);
  }
  if (left->base != right->base)
    return false;
  if ((left->base == LIST || left->base == PTR) && left->size != right->size)
    return false;
  return sameBranchType(left->inner, right->inner);
}
} // namespace

SA::Type *Semantic::handleIf(ASTNode *n) {
  SA::Type *ct = checkExpr(n->ifnode.cond);
  if (ct && !ct->isPoisonTy() && ct->kind == SA::PRIMITIVE &&
      ct->base != BOOL) {
    panic(n->loc, SEM_OTHER_ERROR, "if condition must be boolean");
    n->ifnode.cond->type = SA::Type::poison();
  }

  const std::vector<SemanticTypeState> before = ctx->sym.snapshotTypes();
  ctx->sym.push();
  checkExpr(n->ifnode.thenBranch);
  ctx->sym.pop();
  const std::vector<SemanticTypeState> thenTypes = ctx->sym.snapshotTypes();

  ctx->sym.restoreTypes(before);
  std::vector<SemanticTypeState> elseTypes = before;
  if (n->ifnode.elseBranch) {
    ctx->sym.push();
    checkExpr(n->ifnode.elseBranch);
    ctx->sym.pop();
    elseTypes = ctx->sym.snapshotTypes();
  }

  ctx->sym.restoreTypes(before);
  for (const SemanticTypeState &initial : before) {
    if (!initial.symbol || !initial.isAny)
      continue;
    const SemanticTypeState *thenState =
        findTypeState(thenTypes, initial.symbol);
    const SemanticTypeState *elseState =
        findTypeState(elseTypes, initial.symbol);
    if (!thenState || !elseState ||
        sameBranchType(thenState->type, elseState->type)) {
      if (thenState)
        initial.symbol->type = thenState->type;
      continue;
    }

    panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH,
          "variable has different types across if branches");
    initial.symbol->type = SA::Type::poison();
  }

  return nullptr;
}

SA::Type *Semantic::ternary(ASTNode *n, SA::Type *& type) {
  SA::Type *conditionType = checkExpr(n->ternary.cond);
  if (!conditionType || conditionType->isPoisonTy())
    return conditionType;
  if (conditionType->kind != SA::PRIMITIVE || conditionType->base != BOOL) {
    panic(n->ternary.cond->loc, SEM_OTHER_ERROR,
          "ternary condition must be boolean");
    return SA::Type::poison();
  }

  SA::Type *expected =
      type && !(type->kind == SA::PRIMITIVE && type->base == UNKNOWN) ? type
                                                                      : nullptr;
  SA::Type *thenType = nullptr;
  SA::Type *elseType = nullptr;

  if (n->ternary.thenExpr->kind == AST_NULL &&
      n->ternary.elseExpr->kind != AST_NULL) {
    elseType = checkExpr(n->ternary.elseExpr, expected);
    SA::Type *nullExpected = expected ? expected : elseType;
    thenType = checkExpr(n->ternary.thenExpr, nullExpected);
  } else {
    SA::Type *thenExpected = expected;
    thenType = checkExpr(n->ternary.thenExpr, thenExpected);
    SA::Type *elseExpected = expected ? expected : thenType;
    elseType = checkExpr(n->ternary.elseExpr, elseExpected);
  }

  if (!thenType || !elseType || thenType->isPoisonTy() ||
      elseType->isPoisonTy())
    return SA::Type::poison();
  if (!typesAreCompatible(thenType, elseType)) {
    panic(n->loc, SEM_ASSIGN_TYPE_MISMATCH,
          "ternary branches must have compatible types");
    return SA::Type::poison();
  }
  n->type = expected ? expected : thenType;
  type = n->type;
  return n->type;
}