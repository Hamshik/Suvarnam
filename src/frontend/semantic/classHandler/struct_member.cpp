#include "SymbolTable/SymbolTable.hpp"
#include "ast/ast.h"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstdlib>
#include <string>

SA::Type *Semantic::checkStructMember(ASTNode *n) {
  if (!n)
    return nullptr;
  auto &member = n->as<ASTMember>();
  if (!member.target || member.name.empty())
    return nullptr;

  if (currFnStatic && !currClass.empty() &&
      member.target->kind == AST_VAR &&
      member.target->as<std::string>() == "self" &&
      !ctx->sym.findSym("self")) {
    ASTNode *staticMember =
        newStaticMember(currClass.c_str(), member.name.c_str(), n->loc);
    SA::Type *inferredType = n->type;
    ast_free(member.target);
    *n = std::move(*staticMember);
    n->type = inferredType;
    delete staticMember;
    return checkStaticMember(n);
  }

  SA::Type *targetType = checkExpr(member.target);
  if (targetType && targetType->isPoisonTy())
    return targetType;

  if (!targetType && member.target->kind == AST_VAR &&
      !member.target->as<std::string>().empty() &&
      ctx->sym.structExists(member.target->as<std::string>()) == SUCCESS) {
    ASTNode *staticMember =
        newStaticMember(member.target->as<std::string>().c_str(),
                        member.name.c_str(), n->loc);
    SA::Type *staticType = checkStaticMember(staticMember);
    if (staticType) {
      member.is_static = true;
      member.is_mutable = staticMember->as<ASTStaticMember>().is_mutable;
      n->type = staticType;
    }
    ast_free(staticMember);
    return n->type;
  }
  if (!targetType)
    return nullptr;
  if (targetType->kind == SA::PRIMITIVE && targetType->base == LIST &&
      member.name == "size") {
    n->type = SA::currentArena().make<SA::Type>(I32, nullptr);
    return n->type;
  }
  if (targetType->kind != SA::USER_DEFINED || !targetType->objType) {
    if (member.target->kind == AST_UNOP)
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
      ctx->sym.structField(*targetType->objType, member.name);
  if (!field) {
    if (ctx->sym.staticField(*targetType->objType, member.name))
      warn(n->loc, (warnc)SEM_OTHER_ERROR,
           "Static fields must be accessed with Class::field");
    else
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("struct '%s' has no field named '%s'",
                    targetType->objType->c_str(), member.name.c_str()));
    return nullptr;
  }
  if (field->type && field->type->isPoisonTy())
    return field->type;
  if (field->name.empty() || !field->type) {
    panic(n->loc, SEM_OTHER_ERROR,
          logfMsg("struct '%s' has no field named '%s'",
                  targetType->objType->c_str(), member.name.c_str()));
    return nullptr;
  }

  if (field->access != ACCESS_PUBLIC && currClass != *targetType->objType) {
    panic(n->loc, SEM_OTHER_ERROR, "Field is not accessible here");
    return nullptr;
  }

  member.index = field->index;
  member.is_mutable = field->isMut;
  n->type = field->type;
  return n->type;
}

SA::Type *Semantic::checkStaticMember(ASTNode *n) {
  if (!n)
    return nullptr;
  auto &sm = n->as<ASTStaticMember>();
  if (sm.className.empty() || sm.name.empty())
    return nullptr;
  const std::string &owner = sm.className;
  const Fields *field = ctx->sym.staticField(owner, sm.name);
  if (!field) {
    if (ctx->sym.structField(owner, sm.name))
      panic(n->loc, SEM_OTHER_ERROR,
            "Instance fields require an object; use object.field");
    else
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("class '%s' has no static field named '%s'", owner.c_str(),
                    sm.name.c_str()));
    return nullptr;
  }
  if (field->access != ACCESS_PUBLIC && currClass != owner) {
    panic(n->loc, SEM_OTHER_ERROR, "Static field is not accessible here");
    return nullptr;
  }
  n->type = field->type;
  sm.is_mutable = field->isMut;
  return n->type;
}
