#include "SymbolTable/SymbolTable.hpp"
#include "semantic/semantic.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "frontend/ast/ast.h"
#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "utils/error_handler/error.h"
#include "SymbolTable/SymbolTableInternal.hpp"


char* fn_name = nullptr;

/**
 * Unified structure to hold function signature information
 */

ResolvedSig Semantic::getCallSig(const char* name) {
  ResolvedSig sig = {nullptr, 0, false};
  if (!name) return sig;
  
  // 1. Check the Symbol Table (includes both User functions and SA_lib prototypes)
  if (FnSymbol *f = ctx->sym.fnFind(name)) {
    sig.ret = f->ret;
    sig.paramCount = f->paramCount;
    sig.exists = true;
    return sig; 
  }

  // 2. Check Builtin Registry
  if (BuiltinFunction* b = BuiltinRegistry::instance().lookup(name)) {
    sig.ret = b->return_type;
    sig.paramCount = (int)b->param_types.size();
    sig.exists = true;
    return sig;
  }

  return sig;
}

SA::Type* Semantic::fn(ASTNode *n) {
  fn_name = n->fn_def.symbolName ? n->fn_def.symbolName : n->fn_def.name;

  const std::string savedClass = currClass;
  const bool savedStatic = currFnStatic;
  currClass = n->fn_def.owner ? n->fn_def.owner : "";
  currFnStatic = n->fn_def.isStatic;

  ctx->sym.push();
  for (int i = 0; i < n->fn_def.paramCount; i++) {
    if (!n->fn_def.params[i].type) n->fn_def.params[i].type = new SA::Type(UNKNOWN, NULL);

    SA::Type *parameterType = n->fn_def.params[i].type;
    // The signature carries Class* for codegen. Within the method body,
    // `self` has the class value type so ordinary field checking applies.
    if (!currClass.empty() && !currFnStatic && i == 0 &&
        strcmp(n->fn_def.params[i].name, "self") == 0)
      parameterType = new SA::Type(new std::string(currClass), nullptr);
    
    const bool isMutableReceiver =
        currClass.empty() || currFnStatic || i != 0 ||
        strcmp(n->fn_def.params[i].name, "self") != 0;
    if (!ctx->sym.declare(n->fn_def.params[i].name, &n->isglobal,
       parameterType, nullptr, isMutableReceiver))
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("duplicate parameter name: %s",
                     n->fn_def.params[i].name));
  }

  DataTypes saved_g_fn_ret = fnRet;
  SA::Type* saved_current_fn_ret_type = currFnRet;
  int saved_in_fn = isInFn;
  fnRet = n->type ? n->type->base : UNKNOWN;
  currFnRet = n->type;
  isInFn = 1;
  checkExpr(n->fn_def.body);

  bool isret = fnAlwaysReturns(n->fn_def.body);

  // After semantic-checking the body, ensure that a non-void function returns on all paths.
  if (currFnRet && currFnRet->base != VOID) {
    if (!isret) {
      panic(n->loc, SEM_RETURN_TYPE_MISMATCH,
            "Function declared to return a value, but not all paths return.");
    }
  } else if (n->type && !isret && n->type->base != VOID){
    panic(n->loc, SEM_RETURN_TYPE_MISMATCH,
      "Function declared to return a value, but not all paths return.");

  }

  fnRet = saved_g_fn_ret;
  currFnRet = saved_current_fn_ret_type;
  isInFn = saved_in_fn;
  currClass = savedClass;
  currFnStatic = savedStatic;

  ctx->sym.pop();
  return nullptr;
}

SA::Type* Semantic::ret(ASTNode *n) {
  if (!isInFn) {
    panic(n->loc, SEM_OTHER_ERROR,
          "return statement outside of a function");
  }

  // Case 1: Function declared to return VOID
  if (currFnRet && currFnRet->base == VOID) {
    if (n->ret.value) {
      panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Function declared to return VOID, but a value is returned.");
      return nullptr;
    }
    // Correctly returning VOID type
    return new SA::Type(VOID, nullptr);
  }

  // Case 2: Function declared to return a value (not VOID)
  if (!n->ret.value) {
    panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Function declared to return a value, but nothing is returned.");
    return nullptr;
  }

  // Evaluate the return expression, forcing numeric type if applicable
  if (currFnRet && isNumeric(currFnRet->base)) {
    forceNumericType(n->ret.value, currFnRet->base);
  }

  // Check the type of the return expression, passing the expected return type for inference
  SA::Type* rt = checkExpr(n->ret.value, currFnRet);

  // Handle potential null from checkExpr (error already reported)
  if (!rt) {
    return nullptr;
  }

  // Compare the return expression's type with the function's declared return type
  if (currFnRet && !typesAreEqual(rt, currFnRet)) {
    panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Return expression type does not match function return type.");
    return nullptr;
  }
  
  fn_name = nullptr;
  return rt;
}
