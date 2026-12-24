#pragma once

#include "shared/HIRNode.hpp"
#include "shared/structs.h"
#include <string>
#include <unordered_map>

struct ConstValue {
  bool isConst = false;
  SA::Type *type = nullptr;
  SA::Value value{};
};

ConstValue isConst(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals);
