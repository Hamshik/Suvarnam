#include "SymbolTable/SymbolTable.hpp"
#include "semantic/semantic.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "utils/error_handler/error.h"
#include "SymbolTable/SymbolTableInternal.hpp"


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
    sig.paramCount = b->param_types.size();
    sig.exists = true;
    return sig;
  }

  return sig;
}

SA::Type* Semantic::fn(ASTNode *n) {
  auto &fn_def = n->as<ASTFnDef>();
  const std::string savedClass = currClass;
  const bool savedStatic = currFnStatic;
  currClass = fn_def.otherInfo->owner;
  currFnStatic = fn_def.otherInfo->isStatic;

  ctx->sym.push();
  for (int i = 0; i < static_cast<int>(fn_def.params.size()); i++) {
    SA::Param &param = fn_def.params.at(i);
    if (!param.type) param.type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);

    SA::Type *parameterType = param.type;
    // The signature carries Class* for codegen. Within the method body,
    // `self` has the class value type so ordinary field checking applies.
    if (!currClass.empty() && !currFnStatic && i == 0 &&
        strcmp(param.name, "self") == 0)
      parameterType = SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(currClass), nullptr);
    
    const bool isMutableReceiver =
        currClass.empty() || currFnStatic || i != 0 ||
        strcmp(param.name, "self") != 0;
    if (!ctx->sym.declare(param.name, &n->isglobal,
       parameterType, nullptr, isMutableReceiver))
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("duplicate parameter name: %s",
                     param.name));
  }

  DataTypes saved_g_fn_ret = fnRet;
  SA::Type* saved_current_fn_ret_type = currFnRet;
  int saved_in_fn = isInFn;
  fnRet = n->type ? n->type->base : UNKNOWN;
  currFnRet = n->type;
  isInFn = 1;
  checkExpr(fn_def.body);

  bool isret = fnAlwaysReturns(fn_def.body);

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
  auto &ret = n->as<ASTRet>();
  if (!isInFn) {
    panic(n->loc, SEM_OTHER_ERROR,
          "return statement outside of a function");
  }

  // Case 1: Function declared to return VOID
  if (currFnRet && currFnRet->base == VOID) {
    if (ret.value) {
      panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Function declared to return VOID, but a value is returned.");
      return nullptr;
    }
    // Correctly returning VOID type
    return SA::currentArena().make<SA::Type>(VOID, nullptr);
  }

  // Case 2: Function declared to return a value (not VOID)
  if (!ret.value) {
    panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Function declared to return a value, but nothing is returned.");
    return nullptr;
  }

  // Evaluate the return expression, forcing numeric type if applicable
  if (currFnRet && isNumeric(currFnRet->base)) {
    forceNumericType(ret.value, currFnRet->base);
  }

  // Check the type of the return expression, passing the expected return type for inference
  SA::Type* rt = checkExpr(ret.value, currFnRet);

  // Handle potential null from checkExpr (error already reported)
  if (!rt) {
    return nullptr;
  }

  // Compare the return expression's type with the function's declared return type
  if (currFnRet && !typesAreEqual(rt, currFnRet)) {
    panic( n->loc, SEM_RETURN_TYPE_MISMATCH, "Return expression type does not match function return type.");
    return nullptr;
  }
  
  return rt;
}
