#include "semantic/semantic.hpp"
#include "semantic/typecheck.h"

bool Semantic::literalFitsType(const ASTNode *lit, DataTypes t) {
  if (!lit)
    return false;
  switch (lit->kind) {
  case AST_UNOP:
    return literalFitsType(lit->as<ASTUnop>().operand, t);
  case AST_BINOP: {
    const auto &bin = lit->as<ASTBinop>();
    return literalFitsType(bin.right, t) &&
           literalFitsType(bin.left, t);
  }
  case AST_ASSIGN: {
    const auto &assign = lit->as<ASTAssign>();
    return literalFitsType(assign.rhs, t) &&
           literalFitsType(assign.lhs, t);
  }
  case AST_VAR:
    if (!isNumeric(lit->type->base) || !isNumeric(t))
      return false;
    if (numericBits(lit->type->base) > numericBits(t))
      return false;
    /* Allow widening signed->unsigned; actual sign is checked at runtime
     * elsewhere. */
    return true;
  case AST_NUM: {
    const auto &rawStr = lit->as<ASTLiteral>().raw;
    if (rawStr.empty())
      return false;
    const char *raw = rawStr.c_str();
    switch (t) {
    case I8:
      return is_i8(raw);
    case I16:
      return is_i16(raw);
    case I32:
      return is_i32(raw);
    case I64:
      return is_i64(raw);
    case I128:
      return is_i128(raw);
    case U8:
      return is_u8(raw);
    case U16:
      return is_u16(raw);
    case U32:
      return is_u32(raw);
    case U64:
      return is_u64(raw);
    case U128:
      return is_u128(raw);
    case F32:
      return is_f32(raw);
    case F64:
      return is_f64(raw) || is_f32(raw);
    case F128:
      return is_f128(raw) || is_f64(raw) || is_f32(raw);
    default:
      return false;
    }
  }
  default:
    return false;
  }
}

DataTypes Semantic::promote(DataTypes a, DataTypes b) {
  bool a_is_f = (a == F32 || a == F64 || a == F128);
  bool b_is_f = (b == F32 || b == F64 || b == F128);
  bool a_is_uf = (a == UF32 || a == UF64 || a == UF128);
  bool b_is_uf = (b == UF32 || b == UF64 || b == UF128);

  bool has_signed_float = a_is_f || b_is_f;
  bool has_uf = a_is_uf || b_is_uf;

  bool want_float = has_signed_float || has_uf;
  if (want_float) {
    /* Width promotion (UF participates like F), but preserve UF unless a
     * signed-float is present. */
    bool want_uf = has_uf && !has_signed_float;

    if (a == F128 || b == F128 || a == UF128 || b == UF128)
      return want_uf ? UF128 : F128;
    if (a == F64 || b == F64 || a == UF64 || b == UF64)
      return want_uf ? UF64 : F64;
    return want_uf ? UF32 : F32;
  }

  /* Integer promotion: prefer unsigned if either is unsigned. */
  bool a_unsigned = (a == U8 || a == U16 || a == U32 || a == U64 || a == U128);
  bool b_unsigned = (b == U8 || b == U16 || b == U32 || b == U64 || b == U128);
  bool want_unsigned = a_unsigned || b_unsigned;
  if (want_unsigned) {
    if (a == U128 || b == U128)
      return U128;
    if (a == U64 || b == U64)
      return U64;
    if (a == U32 || b == U32)
      return U32;
    if (a == U16 || b == U16)
      return U16;
    return U8;
  }
  if (a == I128 || b == I128)
    return I128;
  if (a == I64 || b == I64)
    return I64;
  if (a == I32 || b == I32)
    return I32;
  if (a == I16 || b == I16)
    return I16;
  return I8;
}

void Semantic::forceNumericType(ASTNode *n, DataTypes t) {
    if (!n || t == UNKNOWN || !isNumeric(t)) return;
  
  if (!n->type) {
      n->type = SA::currentArena().make<SA::Type>(t, nullptr);
  }

  switch (n->kind) {
  case AST_NUM:
    if (n->type->base == UNKNOWN)
      n->type->base = t;
    break;

  case AST_UNOP: {
    auto &unop = n->as<ASTUnop>();
    if (unop.operand) {
        forceNumericType(unop.operand, t);
    }
    if (n->type->base == UNKNOWN) {
      n->type->base = (unop.operand && unop.operand->type && unop.operand->type->base != UNKNOWN)
                        ? unop.operand->type->base
                        : t;
    }
    break;
  }
  case AST_BINOP: {
    auto &bin = n->as<ASTBinop>();
    forceNumericType(bin.left, t);
    forceNumericType(bin.right, t);
    if (n->type->base == UNKNOWN)
      n->type->base = t;
    break;
  }
  case AST_TERNARY: {
    auto &ternary = n->as<ASTTernary>();
    forceNumericType(ternary.thenExpr, t);
    forceNumericType(ternary.elseExpr, t);
    if (n->type->base == UNKNOWN)
      n->type->base = t;
    break;
  }
  default:
    break;
  }
}
