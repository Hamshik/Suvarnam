#include "SymbolTable/SymbolTable.hpp"
#include "ast/ast.h"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstdlib>
#include <string>

SA::Type *Semantic::checkStructMember(ASTNode *n) {
  if (!n || !n->member.target || !n->member.name)
    return nullptr;

  if (currFnStatic && !currClass.empty() &&
      n->member.target->kind == AST_VAR && n->member.target->var &&
      std::string(n->member.target->var) == "self" &&
      !ctx->sym.findSym("self")) {
    ASTNode *staticMember =
        newStaticMember(currClass.c_str(), n->member.name->c_str(), n->loc);
    SA::Type *inferredType = n->type;
    ast_free(n->member.target);
    delete n->member.name;
    *n = *staticMember;
    n->type = inferredType;
    free(staticMember);
    return checkStaticMember(n);
  }

  SA::Type *targetType = checkExpr(n->member.target);
  if (targetType && targetType->isPoisonTy())
    return targetType;

  // Indexing an Item*[] yields an Item* value; member access on that indexed
  // value is lowered as an explicit dereference in HIR.
  if (targetType && targetType->kind == SA::PRIMITIVE &&
      targetType->base == PTR && targetType->inner &&
      targetType->inner->kind == SA::USER_DEFINED &&
      n->member.target->kind == AST_INDEX &&
      n->member.target->index.target &&
      n->member.target->index.target->type &&
      n->member.target->index.target->type->kind == SA::PRIMITIVE &&
      n->member.target->index.target->type->base == PTR &&
      n->member.target->index.target->type->inner &&
      n->member.target->index.target->type->inner->kind == SA::PRIMITIVE &&
      n->member.target->index.target->type->inner->base == PTR)
    targetType = targetType->inner;

  if (!targetType && n->member.target->kind == AST_VAR &&
      n->member.target->var &&
      ctx->sym.structExists(n->member.target->var) == SUCCESS) {
    ASTNode *staticMember =
        newStaticMember(n->member.target->var, n->member.name->c_str(),
                        n->loc);
    SA::Type *staticType = checkStaticMember(staticMember);
    if (staticType) {
      n->member.is_static = true;
      n->member.is_mutable = staticMember->staticMember.is_mutable;
      n->type = staticType;
    }
    ast_free(staticMember);
    return n->type;
  }
  if (!targetType)
    return nullptr;
  if (targetType->kind == SA::PRIMITIVE && targetType->base == LIST &&
      *n->member.name == "size") {
    n->type = new SA::Type(I32, nullptr);
    return n->type;
  }
  if (targetType->kind != SA::USER_DEFINED || !targetType->objType) {
    if (n->member.target->kind == AST_UNOP)
      return nullptr; // handled by unop handler
    if (targetType->kind != SA::PRIMITIVE || targetType->base != PTR)
      panic(n->loc, SEM_OTHER_ERROR, "Field access requires a struct value");
    else
      panic(n->loc, SEM_OTHER_ERROR,
            "Variable is a pointer, use Dereference/Arrow operator to access "
            "struct fields");
    return nullptr;
  }

  const Fields *field =
      ctx->sym.structField(*targetType->objType, *n->member.name);
  if (!field) {
    if (ctx->sym.staticField(*targetType->objType, *n->member.name))
      panic(n->loc, SEM_OTHER_ERROR,
           "Static fields must be accessed with Class::field");
    else
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("struct '%s' has no field named '%s'",
                    targetType->objType->c_str(), n->member.name->c_str()));
    return nullptr;
  }
  if (field->type && field->type->isPoisonTy())
    return field->type;
  if (field->name.empty() || !field->type) {
    panic(n->loc, SEM_OTHER_ERROR,
          logfMsg("struct '%s' has no field named '%s'",
                  targetType->objType->c_str(), n->member.name->c_str()));
    return nullptr;
  }

  if (field->access != ACCESS_PUBLIC && currClass != *targetType->objType) {
    panic(n->loc, SEM_OTHER_ERROR, "Field is not accessible here");
    return nullptr;
  }

  n->member.index = field->index;
  n->member.is_mutable = field->isMut;
  n->type = field->type;
  return n->type;
}

SA::Type *Semantic::checkStaticMember(ASTNode *n) {
  if (!n || !n->staticMember.className || !n->staticMember.name)
    return nullptr;
  const std::string owner = n->staticMember.className;
  const Fields *field = ctx->sym.staticField(owner, *n->staticMember.name);
  if (!field) {
    if (ctx->sym.structField(owner, *n->staticMember.name))
      panic(n->loc, SEM_OTHER_ERROR,
            "Instance fields require an object; use object.field");
    else
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("class '%s' has no static field named '%s'", owner.c_str(),
                    n->staticMember.name->c_str()));
    return nullptr;
  }
  if (field->access != ACCESS_PUBLIC && currClass != owner) {
    panic(n->loc, SEM_OTHER_ERROR, "Static field is not accessible here");
    return nullptr;
  }
  n->type = field->type;
  n->staticMember.is_mutable = field->isMut;
  return n->type;
}
