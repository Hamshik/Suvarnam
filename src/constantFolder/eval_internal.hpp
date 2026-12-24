#pragma once

#include "constantFolder/eval.hpp"
#include "shared/enums.h"

namespace constant_folder {

// Type & cast helpers (helpers.cpp)
bool isPrimitive(const SA::Type *type);
SA::Type *boolTypeOr(SA::Type *candidate);
long double readAsF128(const SA::Value &v, DataTypes t);
unsigned __int128 readAsU128(const SA::Value &v, DataTypes t);
DataTypes promoteTypes(DataTypes a, DataTypes b);
bool castConst(const ConstValue &in, SA::Type *target, ConstValue &out);

// Numeric & comparison evaluators (numeric.cpp)
bool evalNumericBinop(OP_kind_t op, DataTypes type, const SA::Value &a,
                      const SA::Value &b, SA::Value &out);
bool evalComparison(OP_kind_t op, DataTypes type, const SA::Value &a,
                    const SA::Value &b, SA::Value &out);

// String evaluator (string.cpp)
ConstValue evalStringBinop(const HIRNode *node, const ConstValue &left,
                           const ConstValue &right);

// Expression dispatchers (ops.cpp)
ConstValue evalUnop(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals);
ConstValue evalBinop(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals);

} // namespace constant_folder
