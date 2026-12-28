#include "eval_internal.hpp"
#include "eval/eval.h"

namespace constant_folder {

ConstValue evalUnop(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals) {
  const auto &binary = node->as<HIRBinary>();
  OP_kind_t op = binary.op;
  if (op == OP_ADDR || op == OP_DEREF || op == OP_INC || op == OP_DEC)
    return {};

  ConstValue operand = isConst(binary.left, constGlobals);
  if (!operand.isConst || !isPrimitive(operand.type))
    return {};

  SA::Type *outType = isPrimitive(node->type) ? node->type : operand.type;
  if (op == OP_NOT) {
    bool truthy = (operand.type->base == BOOL)
                      ? operand.value.bval
                      : (readAsF128(operand.value, operand.type->base) != 0.0L);
    return {true, boolTypeOr(node->type), SA::Value{.bval = !truthy}};
  }

  ConstValue casted;
  if (!castConst(operand, outType, casted))
    return {};

  DataTypes type = SA_norm(outType->base);
  SA::Value res{};

  if (SA_is_float(type)) {
    long double x = readAsF128(casted.value, type);
    switch (op) {
    case OP_NEG: res = SA_from_f128(-x, type); return {true, outType, res};
    case OP_POS: res = SA_from_f128(x, type);  return {true, outType, res};
    default: return {};
    }
  }

  if (SA_is_unsigned_int(type)) {
    unsigned __int128 x = readAsU128(casted.value, type);
    switch (op) {
    case OP_NEG:    res = SA_from_u128(0u - x, type); return {true, outType, res};
    case OP_POS:    res = SA_from_u128(x, type);      return {true, outType, res};
    case OP_BITNOT: res = SA_from_u128(~x, type);     return {true, outType, res};
    default: return {};
    }
  }

  if (SA_is_signed_int(type)) {
    __int128 x = SA_as_i128(casted.value, type);
    switch (op) {
    case OP_NEG:    res = SA_from_i128(-x, type); return {true, outType, res};
    case OP_POS:    res = SA_from_i128(x, type);  return {true, outType, res};
    case OP_BITNOT: res = SA_from_i128(~x, type); return {true, outType, res};
    default: return {};
    }
  }

  return {};
}

ConstValue evalBinop(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals) {
  const auto &binary = node->as<HIRBinary>();
  ConstValue left = isConst(binary.left, constGlobals);
  ConstValue right = isConst(binary.right, constGlobals);
  if (!left.isConst || !right.isConst || !isPrimitive(left.type) ||
      !isPrimitive(right.type))
    return {};

  OP_kind_t op = binary.op;

  if ((isPrimitive(node->type) && node->type->base == STRINGS) ||
      left.type->base == STRINGS || right.type->base == STRINGS) {
    return evalStringBinop(node, left, right);
  }

  if (op == OP_AND || op == OP_OR) {
    SA::Type *bType = boolTypeOr(node->type);
    ConstValue lb, rb;
    if (!castConst(left, bType, lb) || !castConst(right, bType, rb))
      return {};
    SA::Value out{};
    if (!evalComparison(op, BOOL, lb.value, rb.value, out))
      return {};
    return {true, bType, out};
  }

  if (isBoolOP(op) || (isPrimitive(node->type) && node->type->base == BOOL)) {
    DataTypes cmpBase = promoteTypes(left.type->base, right.type->base);
    SA::Type cmpType(cmpBase, nullptr);
    ConstValue lc, rc;
    if (!castConst(left, &cmpType, lc) || !castConst(right, &cmpType, rc))
      return {};
    SA::Value out{};
    if (!evalComparison(op, cmpBase, lc.value, rc.value, out))
      return {};
    return {true, boolTypeOr(node->type), out};
  }

  if (!isPrimitive(node->type))
    return {};

  ConstValue lc, rc;
  if (!castConst(left, node->type, lc) || !castConst(right, node->type, rc))
    return {};
  SA::Value out{};
  if (!evalNumericBinop(op, node->type->base, lc.value, rc.value, out))
    return {};
  return {true, node->type, out};
}

} // namespace constant_folder
