#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"
#include <cstddef>
#include <cstdlib>

static bool is_float(ASTNode *n) {
  if (!n) return false;
  if (n->kind == AST_NUM && n->as<ASTLiteral>().raw.find('.') != std::string::npos) return true;
  if (n->type && (n->type->base == F32 || n->type->base == F64 || n->type->base == F128)) return true;
  return false;
}

static bool typesMatch(SA::Type *lhs, SA::Type *rhs) {
  SA::Type *l = lhs;
  SA::Type *r = rhs;

  while (l != nullptr && r != nullptr) {
    // 1. If base types differ (e.g., LIST vs I32) or are both numeric but different, they don't match
    if (l->base != r->base) return false;

    // 2. If they are both LISTs, check sizes (if fixed)
    if (l->base == LIST) {
      if (l->size != r->size)  return false;

      // Move to the next dimension
      l = l->inner;
      r = r->inner;
    } else 
      // They are both primitive types (I32, F32, etc.) and they match
      return true;
  }

  // If one reached nullptr before the other, dimensions don't match
  return l == r;
}

SA::Type *Semantic::listHandle(ASTNode *n, SA::Type *target_type) {
  // 1. Guard: Ensure we are actually looking for a list
  if (!target_type ||
      (target_type->kind == SA::PRIMITIVE &&
       (target_type->base == UNKNOWN || target_type->base == ANY))) {
    target_type = SA::currentArena().make<SA::Type>(LIST, nullptr);
  } else if (target_type->kind != SA::PRIMITIVE ||
             target_type->base != LIST) {
    return nullptr;
  }

  SA::Type *expected_inner = target_type->inner;
  size_t actual_count = 0;

  // 2. Iterate through the elements
  auto &list = n->as<ASTList>();
  {
    for (ASTNode *element : list.elements) {
      if (!element)
        continue;

      // Validate the element against the inner type
      // If element is a list, checkExpr calls list_handle (AST recursion)
      // If element is an i32, checkExpr handles it directly.
      if (!expected_inner ||
            (expected_inner->kind == SA::PRIMITIVE &&
             (expected_inner->base == UNKNOWN || expected_inner->base == ANY))) {
          // Auto-inference: use the first element to define the list's inner type
          expected_inner = checkExpr(element);
          if (!expected_inner)
            return nullptr;
          target_type->inner = expected_inner;
      }

      SA::Type *actual_element_type = checkExpr(element, expected_inner);

      // Use the iterative type matcher to ensure types align
      if (!typesMatch(expected_inner, actual_element_type)) {
        panic(element->loc, SEM_ASSIGN_TYPE_MISMATCH,
              "List element type mismatch");
        return nullptr;
      }

      actual_count++;
    }
  }

  if (target_type->size == 0) 
    target_type->size = actual_count;

  // If the type has a fixed size (e.g., list[i32; 3]), check it
  if (target_type->size != 0 && target_type->size != actual_count) {
    panic(n->loc, SEM_LIST_SIZE_MISMATCH,
        logfMsg("expected %zu no. of elements, got %zu", target_type->size, actual_count));
    return nullptr;
  }

  // Sync the node metadata
  list.count = actual_count;
  n->type = target_type;

  return target_type;
}

SA::Type *Semantic::idxHandle(ASTNode *n) {
  auto &index = n->as<ASTIndex>();
  // 1. Check the TARGET
  // We pass UNKNOWN because we don't know the required type yet
  SA::Type *target_base = checkExpr(index.target);
  if (!target_base)
    return nullptr;
  if (target_base->isPoisonTy()) {
    n->type = target_base;
    return target_base;
  }

  const bool classPointerArray =
      target_base->kind == SA::PRIMITIVE && target_base->base == PTR &&
      target_base->inner && target_base->inner->kind == SA::USER_DEFINED;
  const bool pointerElementArray =
      target_base->kind == SA::PRIMITIVE && target_base->base == PTR &&
      target_base->inner && target_base->inner->kind == SA::PRIMITIVE &&
      target_base->inner->base == PTR && target_base->inner->inner &&
      target_base->inner->inner->kind == SA::USER_DEFINED;
  if (target_base->kind == SA::PRIMITIVE && target_base->base == PTR)
    target_base = target_base->inner;

  if (!target_base ||
      (!classPointerArray && !pointerElementArray &&
       target_base->kind != SA::PRIMITIVE) ||
      (!classPointerArray && !pointerElementArray &&
       target_base->kind == SA::PRIMITIVE &&
       target_base->base != LIST && target_base->base != STRINGS)) {
    panic(index.target->loc, SEM_INDEX_NOT_ARRAY);
    return nullptr;
  }

  // Start with the head of the indexing list
  SA::idxExpr *current_idx = index.idx;

  while (current_idx != NULL && target_base != NULL) {
    // 1. Get the expression node for this specific dimension
    ASTNode *expr = current_idx->exprNode;

    if (!expr) 
      // This is where you were seeing NULL because you were
      // looking in the wrong struct member previously.
      panic(n->loc, INTERNAL_ERROR, "Expr node is null");
    

    // 2. Check the expression type. 
    // We MUST NOT pass the list's inner type here, as indices are always integers.
    // If it's a literal number with no type yet, default it to I32.
    if (expr->kind == AST_NUM && (!expr->type || expr->type->base == UNKNOWN)) 
      expr->type = SA::currentArena().make<SA::Type>(I32, nullptr);
    
    SA::Type *idx_type = checkExpr(expr);

    if (!idx_type || (idx_type->base != I32 && idx_type->base != I64)) 
      panic( expr->loc, SEM_INDEX_NOT_INT);
    

    // 3. Move to the next dimension in the linked list
    if (classPointerArray || pointerElementArray) {
      if (current_idx->next) {
        panic(n->loc, SEM_INDEX_NOT_ARRAY,
              "Class pointers support one index per expression");
        return nullptr;
      }
      current_idx = nullptr;
      break;
    }
    current_idx = current_idx->next;
    target_base = target_base->inner ? target_base->inner : SA::currentArena().make<SA::Type>(CHARACTER, nullptr);
  }

  // 3. Resolve the element type
  if (!target_base) 
    return nullptr;
  
  n->type = target_base;
  return n->type;
}

bool Semantic::isList(ASTNode *target) {
  if (!target)
    return false;
  if (target->kind == AST_INDEX)
    return target->type && target->type->base == LIST;
  if (target->kind != AST_VAR)
    return false;
  const std::string &name = target->as<std::string>();
  if (name.empty())
    return false;

  SemanticSymbolRecord *symbol =
      ctx->sym.findSym(name.c_str());
  if (!symbol)
    return false;

  return symbol->type && symbol->type->base == LIST;
}

SA::Type* get_AST_ret(SA::Type *t, size_t depth){
  if(!t) return nullptr;

  if(depth > 0)
    while(t->inner && (t->base == PTR || t->base == LIST) && depth-- > 0)
      t = t->inner;
    

  return t;

}

void Semantic::idxAssign(ASTNode *&n, ASTNode *&lhs, SA::Type *&final_type) {
  if (!lhs || lhs->kind != AST_INDEX) return;

  auto &lhsIdx = lhs->as<ASTIndex>();
  // 1. Resolve the base type of the object being indexed
  // We pass final_type here in case the target itself needs inference
  SA::Type *current_type = checkExpr(lhsIdx.target, final_type);
  const bool pointerArray =
      current_type && current_type->kind == SA::PRIMITIVE &&
      current_type->base == PTR && current_type->inner &&
      (current_type->inner->kind == SA::USER_DEFINED ||
       (current_type->inner->kind == SA::PRIMITIVE &&
        current_type->inner->base == PTR && current_type->inner->inner &&
        current_type->inner->inner->kind == SA::USER_DEFINED));

  // 2. Mutability Check
  ASTNode *base = lhsIdx.target;
  while (base->kind == AST_INDEX) base = base->as<ASTIndex>().target;

  if (base->kind == AST_VAR) {
    const std::string &baseName = base->as<std::string>();
    // Ensure we check the specific identifier (preserving @ for globals)
    // to avoid accidental shadowing by immutable locals of the same name.
    base->ismut = n->isglobal ? ctx->sym.getTopScope(baseName.c_str())->is_mutable
        : ctx->sym.isMut(baseName.c_str());
    if (!base->ismut) 
      panic(n->loc, SEM_ASSIGN_IMMUTABLE, baseName);
    
  }

  if (pointerArray) {
    SA::idxExpr *index = lhsIdx.idx;
    if (!index || index->next) {
      panic(n->loc, SEM_INDEX_NOT_ARRAY,
            "Class pointers support one index per expression");
      return;
    }

    ASTNode *indexNode = index->exprNode;
    if (indexNode->kind == AST_NUM &&
        (!indexNode->type || indexNode->type->base == UNKNOWN))
      indexNode->type = SA::currentArena().make<SA::Type>(I32, nullptr);
    SA::Type *indexType = checkExpr(indexNode);
    if (!indexType || !Semantic::isNumeric(indexType->base) ||
        is_float(indexNode)) {
      panic(indexNode->loc, SEM_INDEX_NOT_INT);
      return;
    }

    lhs->type = current_type->inner;
    final_type = lhs->type;
    return;
  }

  // 3. Dimensions Check
  SA::idxExpr *curr_idx = lhsIdx.idx;
  while (curr_idx != nullptr) {
    if (!current_type || current_type->base != LIST) {
      panic( curr_idx->exprNode->loc, SEM_ASSIGN_TYPE_MISMATCH,
            "Indexing depth exceeds array dimensions");
      return;
    }

    // IMPORTANT: The index MUST be an integer. 
    // Ensure numeric literals used as indices default to I32.
    if (curr_idx->exprNode->kind == AST_NUM && (!curr_idx->exprNode->type || curr_idx->exprNode->type->base == UNKNOWN))
        curr_idx->exprNode->type = SA::currentArena().make<SA::Type>(I32, nullptr);
    SA::Type *itype = checkExpr(curr_idx->exprNode); 

    if (!itype || !Semantic::isNumeric(itype->base) || is_float(curr_idx->exprNode)) {
      panic( curr_idx->exprNode->loc, SEM_INDEX_NOT_INT);
      break;
    }

    // Peel: list[list[i32]] -> list[i32]
    current_type = current_type->inner;
    curr_idx = curr_idx->next;
  }

  // 4. Final sync
  // If we indexed a list[list[i32]] twice, lhs->type is now i32.
  lhs->type = current_type;
  final_type = current_type;
}
