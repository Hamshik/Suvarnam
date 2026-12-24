#include "eval_internal.hpp"
#include "eval/eval.h"
#include <cmath>

namespace constant_folder {

bool evalNumericBinop(OP_kind_t op, DataTypes type, const SA::Value &a,
                      const SA::Value &b, SA::Value &out) {
  type = SA_norm(type);

  if (SA_is_float(type)) {
    long double x = readAsF128(a, type);
    long double y = readAsF128(b, type);
    if ((op == OP_DIV || op == OP_MOD) && y == 0.0L)
      return false;

    switch (op) {
    case OP_ADD: out = SA_from_f128(x + y, type); return true;
    case OP_SUB: out = SA_from_f128(x - y, type); return true;
    case OP_MUL: out = SA_from_f128(x * y, type); return true;
    case OP_DIV: out = SA_from_f128(x / y, type); return true;
    case OP_POW: out = SA_from_f128(std::pow(x, y), type); return true;
    case OP_MOD: out = SA_from_f128(std::fmod(x, y), type); return true;
    default: return false;
    }
  }

  if (SA_is_unsigned_int(type)) {
    unsigned __int128 x = readAsU128(a, type);
    unsigned __int128 y = readAsU128(b, type);
    if ((op == OP_DIV || op == OP_MOD) && y == 0)
      return false;

    switch (op) {
    case OP_ADD: out = SA_from_u128(x + y, type); return true;
    case OP_SUB: out = SA_from_u128(x - y, type); return true;
    case OP_MUL: out = SA_from_u128(x * y, type); return true;
    case OP_DIV: out = SA_from_u128(x / y, type); return true;
    case OP_MOD: out = SA_from_u128(x % y, type); return true;
    case OP_POW: out = SA_from_u128(SA_pow_u128(x, y).u128, type); return true;
    case OP_LSHIFT:
      if (y >= 128)
        return false;
      out = SA_from_u128(x << static_cast<unsigned int>(y), type);
      return true;
    case OP_RSHIFT:
      if (y >= 128)
        return false;
      out = SA_from_u128(x >> static_cast<unsigned int>(y), type);
      return true;
    case OP_BITAND: out = SA_from_u128(x & y, type); return true;
    case OP_BITOR:  out = SA_from_u128(x | y, type); return true;
    case OP_BITXOR: out = SA_from_u128(x ^ y, type); return true;
    default: return false;
    }
  }

  if (SA_is_signed_int(type)) {
    __int128 x = SA_as_i128(a, type);
    __int128 y = SA_as_i128(b, type);
    if ((op == OP_DIV || op == OP_MOD) && y == 0)
      return false;
    const __int128 minI128 =
        -static_cast<__int128>(~static_cast<unsigned __int128>(0) >> 1) - 1;
    if ((op == OP_DIV || op == OP_MOD) && x == minI128 && y == -1)
      return false;

    switch (op) {
    case OP_ADD: out = SA_from_i128(x + y, type); return true;
    case OP_SUB: out = SA_from_i128(x - y, type); return true;
    case OP_MUL: out = SA_from_i128(x * y, type); return true;
    case OP_DIV: out = SA_from_i128(x / y, type); return true;
    case OP_MOD: out = SA_from_i128(x % y, type); return true;
    case OP_POW:
      if (y < 0)
        return false;
      out = SA_from_i128(SA_pow_i128(x, y).i128, type);
      return true;
    case OP_LSHIFT:
      if (y < 0 || y >= 128)
        return false;
      out = SA_from_i128(x << static_cast<unsigned int>(y), type);
      return true;
    case OP_RSHIFT:
      if (y < 0 || y >= 128)
        return false;
      out = SA_from_i128(x >> static_cast<unsigned int>(y), type);
      return true;
    case OP_BITAND: out = SA_from_i128(x & y, type); return true;
    case OP_BITOR:  out = SA_from_i128(x | y, type); return true;
    case OP_BITXOR: out = SA_from_i128(x ^ y, type); return true;
    default: return false;
    }
  }

  return false;
}

bool evalComparison(OP_kind_t op, DataTypes type, const SA::Value &a,
                    const SA::Value &b, SA::Value &out) {
  type = SA_norm(type);

  if (type == BOOL) {
    switch (op) {
    case OP_AND: out.bval = a.bval && b.bval; return true;
    case OP_OR:  out.bval = a.bval || b.bval; return true;
    case OP_EQ:  out.bval = a.bval == b.bval; return true;
    case OP_NEQ: out.bval = a.bval != b.bval; return true;
    default: return false;
    }
  }

  if (SA_is_float(type)) {
    long double x = readAsF128(a, type);
    long double y = readAsF128(b, type);
    switch (op) {
    case OP_EQ:  out.bval = x == y; return true;
    case OP_NEQ: out.bval = x != y; return true;
    case OP_GT:  out.bval = x > y;  return true;
    case OP_LT:  out.bval = x < y;  return true;
    case OP_GE:  out.bval = x >= y; return true;
    case OP_LE:  out.bval = x <= y; return true;
    default: return false;
    }
  }

  if (SA_is_unsigned_int(type)) {
    unsigned __int128 x = readAsU128(a, type);
    unsigned __int128 y = readAsU128(b, type);
    switch (op) {
    case OP_EQ:  out.bval = x == y; return true;
    case OP_NEQ: out.bval = x != y; return true;
    case OP_GT:  out.bval = x > y;  return true;
    case OP_LT:  out.bval = x < y;  return true;
    case OP_GE:  out.bval = x >= y; return true;
    case OP_LE:  out.bval = x <= y; return true;
    default: return false;
    }
  }

  if (SA_is_signed_int(type)) {
    __int128 x = SA_as_i128(a, type);
    __int128 y = SA_as_i128(b, type);
    switch (op) {
    case OP_EQ:  out.bval = x == y; return true;
    case OP_NEQ: out.bval = x != y; return true;
    case OP_GT:  out.bval = x > y;  return true;
    case OP_LT:  out.bval = x < y;  return true;
    case OP_GE:  out.bval = x >= y; return true;
    case OP_LE:  out.bval = x <= y; return true;
    default: return false;
    }
  }

  return false;
}

} // namespace constant_folder
