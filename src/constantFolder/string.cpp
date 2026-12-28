#include "eval_internal.hpp"
#include "eval/eval.h"
#include <cstdlib>
#include <cstring>
#include <limits>

namespace constant_folder {

ConstValue evalStringBinop(const HIRNode *node, const ConstValue &left,
                           const ConstValue &right) {
  OP_kind_t op = node->as<HIRBinary>().op;

  if (op == OP_ADD && isPrimitive(left.type) && isPrimitive(right.type) &&
      left.type->base == STRINGS && right.type->base == STRINGS) {
    const char *a = left.value.chars ? left.value.chars : "";
    const char *b = right.value.chars ? right.value.chars : "";
    size_t lenA = std::strlen(a);
    size_t lenB = std::strlen(b);
    char *res = static_cast<char *>(std::calloc(1, lenA + lenB + 1));
    if (!res)
      return {};
    std::memcpy(res, a, lenA);
    std::memcpy(res + lenA, b, lenB);
    return {true, node->type, SA::Value{.chars = res}};
  }

  if (op == OP_MUL) {
    const bool leftIsStr = isPrimitive(left.type) && left.type->base == STRINGS;
    const ConstValue &strVal = leftIsStr ? left : right;
    const ConstValue &numVal = leftIsStr ? right : left;
    if (!isPrimitive(strVal.type) || strVal.type->base != STRINGS ||
        !isPrimitive(numVal.type) || !strVal.value.chars)
      return {};

    __int128 count128 = SA_as_i128(numVal.value, numVal.type->base);
    if (count128 < 0 || count128 > std::numeric_limits<int>::max())
      return {};

    size_t count = static_cast<size_t>(count128);
    size_t len = std::strlen(strVal.value.chars);
    if (len != 0 && count > (std::numeric_limits<size_t>::max() - 1) / len)
      return {};

    char *res = static_cast<char *>(std::calloc(1, len * count + 1));
    if (!res)
      return {};
    for (size_t i = 0; i < count; ++i)
      std::memcpy(res + i * len, strVal.value.chars, len);
    return {true, node->type, SA::Value{.chars = res}};
  }

  if ((op == OP_EQ || op == OP_NEQ) && isPrimitive(left.type) &&
      isPrimitive(right.type) && left.type->base == STRINGS &&
      right.type->base == STRINGS) {
    const char *a = left.value.chars ? left.value.chars : "";
    const char *b = right.value.chars ? right.value.chars : "";
    bool eq = std::strcmp(a, b) == 0;
    return {true, boolTypeOr(node->type),
            SA::Value{.bval = (op == OP_EQ) ? eq : !eq}};
  }

  return {};
}

} // namespace constant_folder
