#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstddef>
#include <string.h>

SA::Type *Semantic::checkExprImpl(ASTNode *n, SA::Type *&type) {
  if (!n)
    return nullptr;

  switch (n->kind) {
  case AST_BOOL:
    return n->type;

  case AST_NULL:
    if (type && !(type->kind == SA::PRIMITIVE && type->base == UNKNOWN))
      n->type = type;
    return n->type;

  case AST_TERNARY: 
    return ternary(n, type);

  case AST_NUM:
    return handleNum(n, type);

  case AST_STR:
    if (!n->type || n->type->base == UNKNOWN)
      n->type = SA::currentArena().make<SA::Type>(STRINGS, nullptr);
    n->type->size = n->as<ASTLiteral>().len;
    return n->type;

  case AST_CHAR:
    if (!n->type || n->type->base == UNKNOWN)
      n->type = SA::currentArena().make<SA::Type>(CHARACTER, nullptr);
    n->type->size = n->as<ASTLiteral>().len;
    return n->type;

  case AST_VAR:
    return handleVar(n, type);

  case AST_BINOP:
    return binop(n, type);

  case AST_UNOP:
    return unop(n, type);

  case AST_ASSIGN:
    return assign(n, type);

  case AST_BLOCK: {
    SA::Type *last = nullptr;
    const auto &block = n->as<ASTBlock>();
    {
      for (ASTNode *stmt : block.stmts) {
        last = checkExpr(stmt, type);
        if (importParseFailed)
          return nullptr;
      }
    }
    return last;
  }

  case AST_IF: 
    return handleIf(n);
  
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
    Semantic::globalVarAllowed = false;
    SA::Type *classType = checkStruct(n, type);
    const auto &classDecl = n->as<ASTClassDecl>();
    {
      for (ASTNode *method : classDecl.methods) {
        checkExpr(method, type);
      }
    }
    Semantic::globalVarAllowed = true;
    return classType;
  }

  case AST_CLASS_INIT:
    return checkStructInit(n, type);

  case AST_NEW:
    return checkNew(n);

  case AST_DELETE:
    return checkDelete(n);

  case AST_MEMBER:
    return checkStructMember(n);

  case AST_STATIC_MEMBER:
    return checkStaticMember(n);

  case AST_ENUM:
    return checkEnum(n, type);
  default:
    panic(n->loc, SEM_OTHER_ERROR,
          "unknown AST node in semantic analysis");
    return nullptr;
  }
}
