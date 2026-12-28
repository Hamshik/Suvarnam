#include "constantFolder/eval.hpp"
#include "eval_internal.hpp"

ConstValue isConst(
    const HIRNode *node,
    const std::unordered_map<std::string, ConstValue> &constGlobals) {
  if (!node)
    return {};

  switch (node->kind) {
  case AST_NUM:
  case AST_BOOL:
  case AST_STR:
  case AST_CHAR:
    return {true, node->type, node->as<SA::Value>()};

  case AST_NULL:
    return {true, node->type, SA::Value{}};

  case AST_VAR: {
    const std::string &name = node->as<std::string>();
    if (!node->isglobal || name.empty())
      return {};
    auto it = constGlobals.find(name);
    if (it == constGlobals.end())
      return {};
    return it->second;
  }

  case AST_UNOP:
    return constant_folder::evalUnop(node, constGlobals);

  case AST_BINOP:
    return constant_folder::evalBinop(node, constGlobals);

  default:
    return {};
  }
}
