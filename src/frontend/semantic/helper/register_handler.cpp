#include "SymbolTable/SymbolTable.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "utils/error_handler/error.h"
#include <cstdlib>
#include "semantic/semantic.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"

void Semantic::regGlobalVarAndFn(ASTNode *n) {
  if (!n)
    return;

  if (n->kind == AST_BLOCK) {
    if (n->blockStmts) {
      for (ASTNode *stmt : *n->blockStmts)
        regGlobalVarAndFn(stmt);
    }
    return;
  }

  if (n->kind == AST_ENUM && n->enums.isClass &&
      n->enums.classNode &&
      n->enums.classNode->kind == AST_CLASS) {
    ASTNode *classNode = n->enums.classNode;
    std::string className =
        classNode->classDecl.name ? classNode->classDecl.name : "";
    if (!className.empty()) {
      if (ctx->sym.structExists(className) != SUCCESS)
        ctx->sym.classDeclare(className, classNode);
      else if (ctx->sym.structDefinition(className) != classNode)
        panic(n->loc, SEM_VAR_REDECL, className);
    }
    if (classNode->classDecl.methods) {
      for (ASTNode *method : *classNode->classDecl.methods)
        regGlobalVarAndFn(method);
    }
    return;
  }

  if (n->kind == AST_CLASS) {
    std::string struct_name = n->classDecl.name ? n->classDecl.name : "";
    ctx->sym.classDeclare(struct_name, n);
    // Methods use the existing function registry for now. This makes their
    // signatures visible before any function body is checked, like top-level
    // functions. HIR lowering can later turn them into ordinary functions.
    if (n->classDecl.methods) {
      for (ASTNode *method : *n->classDecl.methods)
        regGlobalVarAndFn(method);
    }
    return;
  }

  // Capture every function signature early
  if (n->kind == AST_FN) {
    const char *fn_name = n->fn_def.symbolName ? n->fn_def.symbolName
                                               : n->fn_def.name;

    // Ensure the function isn't duplicated
    if (ctx->sym.fnFind(fn_name) != nullptr) {
      panic(n->loc, SEM_OTHER_ERROR, "Redefinition of function signature");
    }

    bool is_illegal = false;
    for (int i = 0; i < n->fn_def.paramCount; ++i) {
      if (n->fn_def.params[i].is_variadic) {
        bool paramTyAreEq = i+1 < n->fn_def.paramCount &&
            typesAreEqual(n->fn_def.params[i].type->inner, n->fn_def.params[i+1].type->inner);
        if(paramTyAreEq)
          panic(n->loc, SEM_OTHER_ERROR, "both datatype of same kind is ambigous for varg param");
        
        is_illegal = true;
      } else if(is_illegal){
        panic(n->loc, SEM_OTHER_ERROR, "normal datatype is not allowed b/w the vargs");
      }
    }

    // Build the signature representation and save it to the symbol registry
    FnSymbol *f = new FnSymbol;
    f->name = strdup(fn_name);
    f->ret = n->type; // e.g., I32, VOID, PTR
    f->paramCount = n->fn_def.paramCount;

    // Transfer parameter types to symbol record
    f->params = (SA::Param *)calloc((size_t)f->paramCount, sizeof(SA::Param));
    SA::Param *curr_p = n->fn_def.params;
    for (int i = 0; i < f->paramCount && curr_p; ++i) {
      f->params[i] = curr_p[i];
    }

    // Push into the global functional index map
    ctx->sym.fnDeclareAs(n, fn_name);
  }

  if (n->kind == AST_IMPORT) {
    importer->handleImport(n);
  }
}

void Semantic::registerGlobalVariables(ASTNode *n) {
  if (!n)
    return;

  if (n->kind == AST_BLOCK) {
    if (n->blockStmts) {
      for (ASTNode *stmt : *n->blockStmts)
        registerGlobalVariables(stmt);
    }
    return;
  }

  if (n->kind == AST_ASSIGN && n->assign.isDec) {
    if (n->assign.lhs && n->assign.lhs->kind == AST_VAR) {
      n->isglobal = true;
      assign(n);
    }
  }
}
