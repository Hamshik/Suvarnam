
#include "SymbolTable/SymbolTableInternal.hpp"
#include "ast/ast.h"
#include "frontend/semantic/semantic.hpp"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

SA::Type *Semantic::handleVar(ASTNode *n, SA::Type *&type) {
  const std::string &varName = n->as<std::string>();
  SemanticSymbolRecord *symbol =
      n->isglobal ? ctx->sym.getTopScope(varName.c_str())
                  : ctx->sym.findSym(varName.c_str());
  if (!n->isglobal && symbol && symbol->isGlobal)
    n->isglobal = true;

  if (n->type->base == UNKNOWN) {
    n->type = symbol ? symbol->type : nullptr;
  }

  exitcode_t exit_code = ctx->sym.exists(n);

  switch (exit_code) {
  case NOT_DECLARED:
    if (currFnStatic && !currClass.empty() && varName == "self") {
      panic(n->loc, SEM_OTHER_ERROR,
            "'self' cannot be used in a static method");
      return nullptr;
    }
    if (!currClass.empty() && ctx->sym.staticField(currClass, varName)) {
      ASTNode *fieldAccess = newStaticMember(currClass.c_str(), varName.c_str(), n->loc);
      SA::Type *inferredType = n->type;
      *n = std::move(*fieldAccess);
      n->type = inferredType;
      delete fieldAccess;
      return checkStaticMember(n);
    }
    if (!currClass.empty() && ctx->sym.structField(currClass, varName)) {
      if (currFnStatic) {
        panic(n->loc, SEM_OTHER_ERROR,
              "Static methods cannot access instance fields without an object");
        return nullptr;
      }
      std::string fieldName = varName;
      ASTNode *fieldAccess =
          newMember(newVar("self", UNKNOWN, n->loc), fieldName.c_str(), n->loc);
      SA::Type *inferredType = n->type;
      *n = std::move(*fieldAccess);
      n->type = inferredType;
      delete fieldAccess;
      return checkStructMember(n);
    }
    if (ctx->sym.structExists(varName) != SUCCESS)
      panic(n->loc, SEM_VAR_UNDECL, varName);

    return nullptr;

  case TYPE_MISMATCH:
    if (!symbol || !symbol->isAny)
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("variable type mismatch: %s", varName.c_str()));
    else
      return type;
    n->type = SA::Type::poison();
    return n->type;

  case NOT_DEC_AT_GLOB_SCOPE:
    panic(n->loc, SEM_OTHER_ERROR,
          logfMsg("variable is not declared at global scope: %s", varName.c_str()));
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
  auto &ifnode = n->as<ASTIf>();
  SA::Type *ct = checkExpr(ifnode.cond);
  if (ct && !ct->isPoisonTy() && ct->kind == SA::PRIMITIVE &&
      ct->base != BOOL) {
    panic(n->loc, SEM_OTHER_ERROR, "if condition must be boolean");
    ifnode.cond->type = SA::Type::poison();
  }

  const std::vector<SemanticTypeState> before = ctx->sym.snapshotTypes();
  ctx->sym.push();
  checkExpr(ifnode.thenBranch);
  ctx->sym.pop();
  const std::vector<SemanticTypeState> thenTypes = ctx->sym.snapshotTypes();

  ctx->sym.restoreTypes(before);
  std::vector<SemanticTypeState> elseTypes = before;
  if (ifnode.elseBranch) {
    ctx->sym.push();
    checkExpr(ifnode.elseBranch);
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
  auto &ternary = n->as<ASTTernary>();
  SA::Type *conditionType = checkExpr(ternary.cond);
  if (!conditionType || conditionType->isPoisonTy())
    return conditionType;
  if (conditionType->kind != SA::PRIMITIVE || conditionType->base != BOOL) {
    panic(ternary.cond->loc, SEM_OTHER_ERROR,
          "ternary condition must be boolean");
    return SA::Type::poison();
  }

  SA::Type *expected =
      type && !(type->kind == SA::PRIMITIVE && type->base == UNKNOWN) ? type
                                                                      : nullptr;
  SA::Type *thenType = nullptr;
  SA::Type *elseType = nullptr;

  if (ternary.thenExpr->kind == AST_NULL &&
      ternary.elseExpr->kind != AST_NULL) {
    elseType = checkExpr(ternary.elseExpr, expected);
    SA::Type *nullExpected = expected ? expected : elseType;
    thenType = checkExpr(ternary.thenExpr, nullExpected);
  } else {
    SA::Type *thenExpected = expected;
    thenType = checkExpr(ternary.thenExpr, thenExpected);
    SA::Type *elseExpected = expected ? expected : thenType;
    elseType = checkExpr(ternary.elseExpr, elseExpected);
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