#include "HIRGen/HIRGen.hpp"
#include "shared/HIRNode.hpp"
#include "shared/nodes.h"
#include "shared/structs.h"
#include <algorithm>
#include <cstring>

void panic(SA::Location loc, errc_t code, const char *detail);
unsigned __int128 SA_parse_u128(const char *str, int *ok);
__int128 SA_parse_i128(const char *str, int *ok);


SA::Value handle_num(ASTNode *node);

// Flattens front-end binary sequence trees into a flat vector of Mid-AST
// nodes
void HIRGenerator::flattenSeq(ASTNode *node,
                                    std::vector<HIRNode *> *stmts) {
  if (!node)
    return;

  if (node->kind == AST_SEQ) {
    flattenSeq(node->seq.a, stmts);
    flattenSeq(node->seq.b, stmts);
  } else {
    // 1. Clear any leftover side-effects from previous statements
    sideEffectBuf.clear();

    // 2. Generate the current statement (e.g., AST_CALL for printlns)
    HIRNode *m_node = generate(node);

    // 3. 🎯 THE CRITICAL INJECTION: If generating this statement created
    // __deref temporaries, they MUST be pushed into the final statements array
    // BEFORE this statement!
    if (!sideEffectBuf.empty()) {
      for (auto *side_effect : sideEffectBuf) {
        stmts->push_back(side_effect);
      }
      sideEffectBuf.clear(); // Reset the buffer
    }

    // 4. Now safely append the main statement node that relies on those
    // temporaries
    if (m_node) {
      // Class lowering returns a block containing a struct declaration,
      // lowered globals, and ordinary function definitions. Keep those at
      // module level so generic global/function passes can see them.
      if (node->kind == AST_CLASS && m_node->kind == AST_BLOCK &&
          m_node->blockStmts) {
        stmts->insert(stmts->end(), m_node->blockStmts->begin(),
                      m_node->blockStmts->end());
      } else {
        stmts->push_back(m_node);
      }
    } else {
      panic(node->loc, INTERNAL_ERROR,
            "MASTGen: Failed to lower node kind");
    }
  }
}


HIRNode *HIRGenerator::emitIdx(ASTNode *node) {
  HIRNode *target_node = generate(node->index.target);
  
  if (target_node && target_node->type && target_node->type->base == STRINGS) {
    std::vector<HIRNode *> *call_args = new std::vector<HIRNode *>();
    call_args->push_back(target_node);

    SA::idxExpr *curr_idx = node->index.idx;
    while (curr_idx) {
      if (HIRNode *lowered_idx = generate(curr_idx->exprNode)) {
        call_args->push_back(lowered_idx);
      }
      curr_idx = curr_idx->next;
    }

    HIRNode *call_node = createCall(
        "_SA_getCharAt", call_args,
        node->type ? node->type : new SA::Type(CHARACTER, nullptr));
      
    call_node->loc = node->loc;
    return call_node;
  }

  const SA::Type *targetType = node->index.target->type;
  const bool isPointerSlotIndex =
      targetType && targetType->kind == SA::PRIMITIVE &&
      targetType->base == PTR && targetType->inner &&
      targetType->inner->kind == SA::PRIMITIVE &&
      targetType->inner->base == PTR;
  const bool isClassPointerIndex =
      targetType && targetType->kind == SA::PRIMITIVE &&
      targetType->base == PTR && targetType->inner &&
      targetType->inner->kind == SA::USER_DEFINED;
  HIRNode *index_node = new HIRNode(
      isPointerSlotIndex ? ASTKind::AST_PTR_SLOT_INDEX
                         : (isClassPointerIndex ? ASTKind::AST_PTR_INDEX
                                                : ASTKind::AST_INDEX));
  index_node->index.target = target_node;
  index_node->type = isClassPointerIndex && !isPointerSlotIndex
                         ? new SA::Type(PTR, node->type)
                         : node->type;
  index_node->loc = node->loc;

  // Instantiate the vector allocation heap pointer
  index_node->index.idx = new std::vector<HIRNode *>();
  index_node->index.islhs = node->index.islhs;

  // 🎯 FIX: Process and translate frontend index sequences to vector layout
  // If node->index.idx is a linked list sequence of frontend AST nodes:
  SA::idxExpr *curr_idx = node->index.idx;
  while (curr_idx) {
    if (HIRNode *lowered_idx = generate(curr_idx->exprNode)) {
      index_node->index.idx->push_back(lowered_idx);
    }
    curr_idx = curr_idx->next;
  }

  // 🎯 Add this ONLY if your test shows the indices are inverted:
  std::reverse(index_node->index.idx->begin(), index_node->index.idx->end());

  return index_node;
}

SA::Value handle_num(ASTNode *node) {
  if (!node || !node->literal.raw) {
    panic(node ? node->loc : (SA::Location){0}, NUM_LITERAL_UNSUPPORTED,
          "Numeric literal missing raw string value");
    return (SA::Value){0};
  }

  DataTypes base =
      (node->type && node->type->base != UNKNOWN) ? node->type->base : I32;
  SA::TypedVal v = {.type = node->type ? node->type : new SA::Type(base, NULL)};
  const char *raw = node->literal.raw;

  switch (base) {
  case I8:
  case I16:
  case I32:
  case I64: {
    long long val = strtoll(raw, NULL, 10);

    if (base == I8)
      v.val.i8 = (int8_t)val;
    else if (base == I16)
      v.val.i16 = (int16_t)val;
    else if (base == I32)
      v.val.i32 = (int32_t)val;
    else
      v.val.i64 = (int64_t)val;

    break;
  }

  case U8:
  case U16:
  case U32:
  case U64: {
    unsigned long long val = strtoull(raw, NULL, 10);

    if (base == U8)
      v.val.u8 = (uint8_t)val;
    else if (base == U16)
      v.val.u16 = (uint16_t)val;
    else if (base == U32)
      v.val.u32 = (uint32_t)val;
    else
      v.val.u64 = (uint64_t)val;

    break;
  }

  case I128:
  case U128: {
    int ok = 0;
    if (base == I128)
      v.val.i128 = SA_parse_i128(raw, &ok);
    else
      v.val.u128 = SA_parse_u128(raw, &ok);

    if (!ok) {
      panic(node->loc, NUM_LITERAL_UNSUPPORTED,
            "Failed to parse 128-bit literal");
      return (SA::Value){0};
    }
    break;
  }

  case F32:
  case UF32:
    v.val.f32 = strtof(raw, NULL);
    break;

  case F64:
  case UF64:
    v.val.f64 = strtod(raw, NULL);
    break;

  case F128:
  case UF128:
    v.val.f128 = strtold(raw, NULL);
    break;

  default:
    panic(node->loc, NUM_LITERAL_UNSUPPORTED,
          "Unsupported numeric base type");
    return (SA::Value){0};
  }

  return v.val;
}

HIRNode *HIRGenerator::createVar(ASTNode *node) {
  HIRNode *m_node = new HIRNode(ASTKind::AST_VAR);
  m_node->name = strdup(node->var);
  m_node->type = node->type;
  if (node->var && strcmp(node->var, "self") == 0 &&
      !currSelfClass.empty()) {
    auto *classType = new SA::Type(new std::string(currSelfClass), nullptr);
    m_node->type = new SA::Type(PTR, classType);
  }
  m_node->isglobal = node->isglobal;
  m_node->loc = node->loc;
  return m_node;
}

bool HIRGenerator::isParam(const std::string& name) const {
  return currParams.find(name) != currParams.end();
}
