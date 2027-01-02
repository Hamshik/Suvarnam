#include "HIRGen/HIRGen.hpp"
#include "shared/HIRNode.hpp"
#include "shared/nodes.h"
#include "shared/structs.h"
#include <algorithm>
#include <cstring>

#include "utils/error_handler/error.h"
unsigned __int128 SA_parse_u128(const char *str, int *ok);
__int128 SA_parse_i128(const char *str, int *ok);


SA::Value handle_num(ASTNode *node);

void HIRGenerator::lowerStatements(ASTNode *node,
                                   std::vector<HIRNode *> *stmts) {
  if (!node || !stmts)
    return;

  if (node->kind == AST_BLOCK) {
    lowerStatements(&node->as<ASTBlock>().stmts, stmts);
    return;
  }

  // 1. Clear any leftover side-effects from previous statements
  sideEffectBuf.clear();

  // 2. Generate the current statement (e.g., AST_CALL for printlns)
  HIRNode *m_node = generate(node);

  // 3. Inject __deref temporaries before the statement that relies on them
  if (!sideEffectBuf.empty()) {
    stmts->insert(stmts->end(), sideEffectBuf.begin(), sideEffectBuf.end());
    sideEffectBuf.clear();
  }

  // 4. Append the lowered statement node
  if (m_node) {
    // Class and enum lowering return blocks containing declarations,
    // lowered globals, and functions that module-level passes must see.
    if ((node->kind == AST_CLASS || node->kind == AST_ENUM) &&
        m_node->kind == AST_BLOCK) {
      if (auto *block = m_node->tryAs<HIRBlock>(); block && block->stmts) {
        stmts->insert(stmts->end(), block->stmts->begin(),
                      block->stmts->end());
      } else {
        stmts->push_back(m_node);
      }
    } else {
      stmts->push_back(m_node);
    }
  } else {
    panic(node->loc, INTERNAL_ERROR, "MASTGen: Failed to lower node kind");
  }
}

void HIRGenerator::lowerStatements(const std::vector<ASTNode *> *nodes,
                                   std::vector<HIRNode *> *stmts) {
  if (!nodes || !stmts)
    return;
  for (ASTNode *node : *nodes) {
    lowerStatements(node, stmts);
  }
}


HIRNode *HIRGenerator::emitIdx(ASTNode *node) {
  const auto &srcIdx = node->as<ASTIndex>();
  HIRNode *target_node = generate(srcIdx.target);
  
  if (target_node && target_node->type && target_node->type->base == STRINGS) {
    std::vector<HIRNode *> *call_args = new std::vector<HIRNode *>();
    call_args->push_back(target_node);

    SA::idxExpr *curr_idx = srcIdx.idx;
    while (curr_idx) {
      if (HIRNode *lowered_idx = generate(curr_idx->exprNode)) {
        call_args->push_back(lowered_idx);
      }
      curr_idx = curr_idx->next;
    }

    HIRNode *call_node = createCall(
        "_SA_getCharAt", call_args,
        node->type ? node->type : ctx->arena.make<SA::Type>(CHARACTER, nullptr));
      
    call_node->loc = node->loc;
    return call_node;
  }

  const SA::Type *targetType = srcIdx.target->type;
  const bool isPointerSlotIndex =
      targetType && targetType->kind == SA::PRIMITIVE &&
      targetType->base == PTR && targetType->inner &&
      targetType->inner->kind == SA::PRIMITIVE &&
      targetType->inner->base == PTR;
  const bool isClassPointerIndex =
      targetType && targetType->kind == SA::PRIMITIVE &&
      targetType->base == PTR && targetType->inner &&
      targetType->inner->kind == SA::USER_DEFINED;
  HIRNode *index_node = makeHIRNode(ctx->arena, 
      isPointerSlotIndex ? ASTKind::AST_PTR_SLOT_INDEX
                         : (isClassPointerIndex ? ASTKind::AST_PTR_INDEX
                                                : ASTKind::AST_INDEX));
  auto &idx = index_node->as<HIRIndex>();
  idx.target = target_node;
  index_node->type = isClassPointerIndex && !isPointerSlotIndex
                         ? ctx->arena.make<SA::Type>(PTR, node->type)
                         : node->type;
  index_node->loc = node->loc;

  // Instantiate the vector allocation heap pointer
  idx.idx = new std::vector<HIRNode *>();
  idx.islhs = srcIdx.islhs;

  // 🎯 FIX: Process and translate frontend index sequences to vector layout
  // If srcIdx.idx is a linked list sequence of frontend AST nodes:
  SA::idxExpr *curr_idx = srcIdx.idx;
  while (curr_idx) {
    if (HIRNode *lowered_idx = generate(curr_idx->exprNode)) {
      idx.idx->push_back(lowered_idx);
    }
    curr_idx = curr_idx->next;
  }

  // 🎯 Add this ONLY if your test shows the indices are inverted:
  std::reverse(idx.idx->begin(), idx.idx->end());

  return index_node;
}

SA::Value handle_num(ASTNode *node) {
  const auto *lit = node ? node->tryAs<ASTLiteral>() : nullptr;
  if (!lit || lit->raw.empty()) {
    panic(node ? node->loc : (SA::Location){0}, NUM_LITERAL_UNSUPPORTED,
          "Numeric literal missing raw string value");
    return (SA::Value){0};
  }

  DataTypes base =
      (node->type && node->type->base != UNKNOWN) ? node->type->base : I32;
  SA::TypedVal v = {.type = node->type ? node->type : SA::currentArena().make<SA::Type>(base, nullptr)};
  const char *raw = lit->raw.c_str();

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
  const std::string &varName = node->as<std::string>();
  HIRNode *m_node = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
  m_node->as<std::string>() = varName;
  m_node->type = node->type;
  if (varName == "self" && !currSelfClass.empty()) {
    auto *classType = ctx->arena.make<SA::Type>(SA::currentArena().make<std::string>(currSelfClass), nullptr);
    m_node->type = ctx->arena.make<SA::Type>(PTR, classType);
  }
  m_node->isglobal = node->isglobal;
  m_node->loc = node->loc;
  return m_node;
}

bool HIRGenerator::isParam(const std::string& name) const {
  return currParams.find(name) != currParams.end();
}
