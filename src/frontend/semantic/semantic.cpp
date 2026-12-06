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
