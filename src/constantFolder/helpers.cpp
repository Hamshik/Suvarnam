#include "eval_internal.hpp"
#include "eval/eval.h"

namespace constant_folder {

bool isPrimitive(const SA::Type *type) {
  return type && type->kind == SA::PRIMITIVE;
}

SA::Type *boolTypeOr(SA::Type *candidate) {
  if (isPrimitive(candidate) && candidate->base == BOOL)
    return candidate;
  return SA::currentArena().make<SA::Type>(BOOL, nullptr);
}

// Wraps eval_helper.cpp's SA_as_f128 / SA_as_u128 / SA_promote_runtime while
// guarding the I64 cases that eval_helper.cpp currently mishandles.
long double readAsF128(const SA::Value &v, DataTypes t) {
  if (t == I64)
    return static_cast<long double>(v.i64);
  return SA_as_f128(v, t);
}

unsigned __int128 readAsU128(const SA::Value &v, DataTypes t) {
  if (t == I64)
    return static_cast<unsigned __int128>(static_cast<uint64_t>(v.i64));
  return SA_as_u128(v, t);
}

DataTypes promoteTypes(DataTypes a, DataTypes b) {
  if (!SA_is_float(a) && !SA_is_float(b) &&
      !SA_is_unsigned_int(a) && !SA_is_unsigned_int(b) &&
      (a == I64 || b == I64)) {
    return (a == I128 || b == I128) ? I128 : I64;
  }
  return SA_promote_runtime(a, b);
}

bool castConst(const ConstValue &in, SA::Type *target, ConstValue &out) {
  if (!in.isConst || !isPrimitive(in.type) || !isPrimitive(target))
    return false;

  DataTypes srcBase = in.type->base;
  DataTypes dstBase = target->base;

  if (srcBase == dstBase) {
    out = {true, target, in.value};
    return true;
  }

  if (dstBase == BOOL) {
    SA::Value v{};
    v.bval = readAsF128(in.value, srcBase) != 0.0L;
    out = {true, target, v};
    return true;
  }

  if (srcBase == I64) {
    if (SA_is_float(dstBase)) {
      out = {true, target, SA_from_f128(readAsF128(in.value, srcBase), dstBase)};
      return true;
    }
    if (SA_is_unsigned_int(dstBase)) {
      out = {true, target, SA_from_u128(readAsU128(in.value, srcBase), dstBase)};
      return true;
    }
    if (SA_is_signed_int(dstBase)) {
      out = {true, target, SA_from_i128(SA_as_i128(in.value, srcBase), dstBase)};
      return true;
    }
    return false;
  }

  SA::TypedVal cast = SA_cast_typed({in.type, in.value}, target);
  out = {true, target, cast.val};
  return true;
}

} // namespace constant_folder
