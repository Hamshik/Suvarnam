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
    const auto &block = n->as<ASTBlock>();
    if (block.stmts) {
      for (ASTNode *stmt : *block.stmts)
        regGlobalVarAndFn(stmt);
    }
    return;
  }

  if (n->kind == AST_ENUM) {
    const auto &enums = n->as<ASTEnum>();
    if (enums.isClass && enums.classNode && enums.classNode->kind == AST_CLASS) {
      ASTNode *classNode = enums.classNode;
      const auto &classDecl = classNode->as<ASTClassDecl>();
      const std::string &className = classDecl.name;
      if (!className.empty()) {
        if (ctx->sym.structExists(className) != SUCCESS)
          ctx->sym.classDeclare(const_cast<std::string &>(className), classNode);
        else if (ctx->sym.structDefinition(className) != classNode)
          panic(n->loc, SEM_VAR_REDECL, className);
      }
      if (classDecl.methods) {
        for (ASTNode *method : *classDecl.methods)
          regGlobalVarAndFn(method);
      }
      return;
    }
  }

  if (n->kind == AST_CLASS) {
    const auto &classDecl = n->as<ASTClassDecl>();
    ctx->sym.classDeclare(const_cast<std::string &>(classDecl.name), n);
    // Methods use the existing function registry for now. This makes their
    // signatures visible before any function body is checked, like top-level
    // functions. HIR lowering can later turn them into ordinary functions.
    if (classDecl.methods) {
      for (ASTNode *method : *classDecl.methods)
        regGlobalVarAndFn(method);
    }
    return;
  }

  // Capture every function signature early
  if (n->kind == AST_FN) {
    const auto &fn_def = n->as<ASTFnDef>();
    const char *fn_name = !fn_def.otherInfo->symbolName.empty() ? fn_def.otherInfo->symbolName.c_str()
                                                     : fn_def.name.c_str();

    // Ensure the function isn't duplicated
    if (ctx->sym.fnFind(fn_name) != nullptr) {
      panic(n->loc, SEM_OTHER_ERROR, "Redefinition of function signature");
    }

    bool is_illegal = false;
    for (size_t i = 0; i < fn_def.params->size(); ++i) {
      const SA::Param &param = fn_def.params->at(i);
      if (param.is_variadic) {
        bool paramTyAreEq = i + 1 < fn_def.params->size() &&
            typesAreEqual(param.type->inner, fn_def.params->at(i + 1).type->inner);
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
    f->paramCount = fn_def.params->size();

    // Transfer parameter types to symbol record
    f->params = (SA::Param *)calloc((size_t)f->paramCount, sizeof(SA::Param));
    for (int i = 0; i < f->paramCount; ++i)
      f->params[i] = fn_def.params->at(i);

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
    const auto &block = n->as<ASTBlock>();
    if (block.stmts) {
      for (ASTNode *stmt : *block.stmts)
        registerGlobalVariables(stmt);
    }
    return;
  }

  if (n->kind == AST_ASSIGN) {
    const auto &assignNode = n->as<ASTAssign>();
    if (assignNode.isDec && assignNode.lhs && assignNode.lhs->kind == AST_VAR) {
      n->isglobal = true;
      assign(n);
    }
  }
}
