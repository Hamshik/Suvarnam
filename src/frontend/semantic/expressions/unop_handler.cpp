#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"
#include "semantic/semantic.hpp" // for checkExpr, Semantic::typeError, is_numeric, Semantic::isInt
#include <cstddef>
#include <string>

extern File* file; // global file

ASTNode* Semantic::getBaseVar(const char* name){
  if(!name) return nullptr;

  auto symbol = ctx->sym.findSym(name);
  if(!symbol) return nullptr;

  if(symbol->node_ptr->kind == AST_UNOP && symbol->node_ptr->as<ASTUnop>().op == OP_ADDR)
    return getBaseVar(symbol->node_ptr->as<ASTUnop>().operand->as<std::string>().c_str());

  return symbol->node_ptr;
}

SA::Type* Semantic::unop(ASTNode *n, SA::Type* type) {
  auto &unop = n->as<ASTUnop>();
  SA::Type* t = checkExpr(unop.operand, type);
  if (!t || t->isPoisonTy()) {
    n->type = SA::Type::poison();
    return n->type;
  }

  switch (unop.op) {
  case OP_NOT:
    if (t->kind != SA::PRIMITIVE || t->base != BOOL) {
      Semantic::typeError(n, "Operator ! expects bool");
      return n->type;
    }
    n->type = SA::currentArena().make<SA::Type>(BOOL, nullptr);
    return n->type;

  case OP_ADDR:{
    if (!unop.operand || unop.operand->kind != AST_VAR) {
      Semantic::typeError(n,
                          "address-of currently requires a variable name");
      return n->type;
    }

    n->type = SA::currentArena().make<SA::Type>(PTR, t);
    auto node = getBaseVar(unop.operand->as<std::string>().c_str());
    if (!node)
      return nullptr;
    const std::string &name =
        node->kind == AST_ASSIGN ? node->as<ASTAssign>().lhs->as<std::string>()
                                 : node->as<std::string>();
    if(!node->ismut && unop.operand->ismut) panic(n->loc, SEM_ASSIGN_IMMUTABLE, name);

    // 🎯 Save reference capability right inside the pointer type layout layer
    n->type->ismut = unop.operand->ismut;

    return n->type;
  }

  case OP_DEREF:
    // If the operand is a nested deref, checkExpr will resolve it first!
    if (!t) return t;
    
    if (t->kind != SA::PRIMITIVE || t->base != PTR) {
        Semantic::typeError(n, "dereference requires a pointer type");
        return nullptr;
    }
    
    if (!t->inner) {
        Semantic::typeError(n, "pointer target type is missing");
        return nullptr;
    }
        
    // Deeply assign the unwrapped inner type to this node's resolution frame
    n->type = t->inner; 
    return n->type;

  default:
    break;
  }

  /* If a numeric literal has no type yet, default it for unary numeric ops.
   */
  if (unop.operand && unop.operand->kind == AST_NUM &&
      unop.operand->type->base == UNKNOWN) {
    unop.operand->type = SA::currentArena().make<SA::Type>(I32, nullptr);
    t = unop.operand->type;
  }

  if (t->kind != SA::PRIMITIVE || !Semantic::isNumeric(t->base)) {
    panic(n->loc, SEM_UNARY_NEEDS_NUM);
    n->type = SA::Type::poison();
    return n->type;
  }

  if ((unop.op == OP_INC || unop.op == OP_DEC) &&
      !ctx->sym.isMut(unop.operand->as<std::string>().c_str()))
    panic(n->loc, SEM_ASSIGN_IMMUTABLE, "cannot increment/decrement immutable variable");

  if (unop.op == OP_BITNOT && !Semantic::isInt(t->base)) {
    panic(n->loc, SEM_UNARY_NEEDS_NUM,
          "bitwise not requires integer type");
  }

  if (!n->type || n->type->base == UNKNOWN)
    n->type = t;
  return t;
}
