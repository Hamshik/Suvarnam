#include "SymbolTable/BuiltinRegistry.hpp"
#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "frontend/ast/ast.h"
#include "utils/error_handler/error.h"
#include <cctype>
#include <cstddef>
#include <string.h>

extern ASTNode *root;

namespace {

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
  if ((left->base == LIST || left->base == PTR) &&
      left->size != right->size)
    return false;
  return sameBranchType(left->inner, right->inner);
}

const SemanticTypeState *findTypeState(
    const std::vector<SemanticTypeState> &states,
    const SemanticSymbolRecord *symbol) {
  for (const SemanticTypeState &state : states) {
    if (state.symbol == symbol)
      return &state;
  }
  return nullptr;
}

} // namespace

void Semantic::main(ASTNode *root) {
  if (!root)
    return;

  const bool outermost_check = checkDepth++ == 0;
  if (outermost_check)
    importParseFailed = false;

  BuiltinRegistry::instance().bootstrap();
  regGlobalVarAndFn(root);
  registerGlobalVariables(root);
  ctx->sym.push();

  checkExpr(root);

  ctx->sym.pop();
  --checkDepth;
}

/* Main recursive checker */

SA::Type *Semantic::checkExpr(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;
  if (n->type && n->type->isPoisonTy())
    return n->type;

  const size_t errorsBefore = err_no;
  SA::Type *result = checkExprImpl(n, type);
  if (err_no > errorsBefore) {
    n->type = SA::Type::poison();
    return n->type;
  }
  if (result && result->isPoisonTy())
    n->type = result;
  return result;
}

SA::Type *Semantic::checkExprImpl(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;

  switch (n->kind) {
  case AST_BOOL:
    return n->type;

  case AST_NUM:
    return handleNum(n, type);

  case AST_STR:
    if (!n->type || n->type->base == UNKNOWN)
      n->type = new SA::Type(STRINGS, NULL);
    n->type->size = n->literal.len;
    return n->type;

  case AST_CHAR:
    if (!n->type || n->type->base == UNKNOWN)
      n->type = new SA::Type(CHARACTER, NULL);
    n->type->size = n->literal.len;
    return n->type;

  case AST_VAR: {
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
      if (currFnStatic && !currClass.empty() &&
          strcmp(n->var, "self") == 0) {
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
        ASTNode *fieldAccess = newMember(
            newVar("self", UNKNOWN, n->loc), fieldName, n->loc);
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

  case AST_BINOP:
    return binop(n, type);

  case AST_UNOP:
    return unop(n, type);

  case AST_ASSIGN:
    return assign(n, type);

  case AST_SEQ:
    checkExpr(n->seq.a, type);
    if (importParseFailed)
      return nullptr;
    return checkExpr(n->seq.b, type);

  case AST_IF: {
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
    if (n->ifnode.elseBranch)
    {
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

  case AST_FOR:
    return checkForLoop(n, type);

  case AST_RANGE:
    return checkRange(n, type);

  case AST_WHILE:
    return checkWhileLoop(n, type);

  case AST_BREAK:
  case AST_CONTINUE:
    return checkUncondBranch(n, type);

  case AST_FN: {
    Semantic::globalVarAllowed = false;
    SA::Type *fnTy = fn(n);
    Semantic::globalVarAllowed = true;
    return fnTy;
  }

  case AST_CALL:
    return call(n); // The 'call' function (not provided) needs to be updated to
                    // accept ASTNode*

  case AST_RETURN:
    return ret(n);

  case AST_IMPORT:
    return importer->handleImport(n);

  case AST_LIST: {
    SA::Type *inferred_list_type = listHandle(n, type);
    if (type && type->base == UNKNOWN)
      type = inferred_list_type; // Update the passed-in reference
    return inferred_list_type;
  }

  case AST_INDEX:
    return idxHandle(n);

  case AST_CLASS: {
    SA::Type *classType = checkStruct(n, type);
    checkExpr(n->classDecl.methods, type);
    return classType;
  }

  case AST_CLASS_INIT:
    return checkStructInit(n, type);

  case AST_MEMBER:
    return checkStructMember(n);

  case AST_STATIC_MEMBER:
    return checkStaticMember(n);

  case AST_BLOCK:
    return checkExpr(n->block.block, type);

  default:
    panic(n->loc, SEM_OTHER_ERROR,
          "unknown AST node in semantic analysis");
    return nullptr;
  }
}
