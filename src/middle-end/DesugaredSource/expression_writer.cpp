#include "DesugaredSourceWriter.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"

#include <ostream>

namespace DesugaredSource {

static bool getBuiltinVarargFixedCount(const char *name, size_t &fixedCount) {
  BuiltinFunction *builtin = BuiltinRegistry::instance().lookup(name);
  if (!builtin)
    return false;

  for (const SA::Param *param : builtin->param_types) {
    if (!param || !param->type)
      return false;
    if (param->type->base == UNKNOWN)
      return true;
    ++fixedCount;
  }
  return false;
}

void Writer::writeName(const char *name) {
  if (!name)
    return;
  for (const char *p = name; *p; ++p) {
    if (p[0] == ':' && p[1] == ':') {
      out_ << '_';
      ++p;
      continue;
    }
    out_ << (static_cast<unsigned char>(*p) >= 32 ? *p : '_');
  }
}

bool Writer::writeExpression(const HIRNode *node) {
  if (!node)
    return false;
  switch (node->kind) {
  case AST_ASSIGN: {
    const auto &assign = node->as<HIRAssign>();
    if (!writeExpression(assign.target))
      return false;
    text(" = ");
    if (!writeExpression(assign.value))
      return false;
    return true;
  }
  case AST_NUM:
    return writeNumber(node);
  case AST_STR:
    return writeEscaped(out_, node->as<SA::Value>().chars, '"');
  case AST_CHAR:
    return writeEscaped(out_, node->as<SA::Value>().chars, '\'');
  case AST_BOOL:
    text(node->as<SA::Value>().bval ? "true" : "false");
    return true;
  case AST_NULL:
    text("null");
    return true;
  case AST_SIZEOF:
    text("len(");
    if (!writeType(out_, node->type))
      return false;
    character(')');
    return true;
  case AST_VAR: {
    const std::string &name = node->as<std::string>();
    if (name.empty())
      return false;
    if (node->isglobal)
      character('@');
    writeName(name.c_str());
    return true;
  }
  case AST_FUNCTION_REF: {
    const std::string &name = node->as<std::string>();
    if (name.empty())
      return false;
    writeName(name.c_str());
    return true;
  }
  case AST_BINOP: {
    const auto &binary = node->as<HIRBinary>();
    const char *op = operatorName(binary.op);
    if (!op)
      return false;
    character('(');
    if (!writeExpression(binary.left))
      return false;
    character(' ');
    text(op);
    character(' ');
    if (!writeExpression(binary.right))
      return false;
    character(')');
    return true;
  }
  case AST_UNOP: {
    const auto &binary = node->as<HIRBinary>();
    const char *op = operatorName(binary.op);
    if (!op)
      return false;
    if (binary.op == OP_INC || binary.op == OP_DEC) {
      if (!writeExpression(binary.left))
        return false;
      text(op);
      return true;
    }
    text(op);
    return writeExpression(binary.left);
  }
  case AST_CALL: {
    const auto &call = node->as<HIRCall>();
    if (call.targetFb.empty() || !call.args)
      return false;
    writeName(call.targetFb.c_str());
    character('(');
    {
      size_t fixedParamCount = 0;
      const bool isBuiltinVararg =
          getBuiltinVarargFixedCount(call.targetFb.c_str(), fixedParamCount);
      bool firstArg = true;
      auto writeArg = [&](const HIRNode *arg) {
        if (!firstArg)
          text(", ");
        firstArg = false;
        return writeExpression(arg);
      };

      for (size_t i = 0; i < call.args->size(); ++i) {
        const HIRNode *arg = (*call.args)[i];
        if (isBuiltinVararg && i == fixedParamCount && arg &&
            arg->kind == AST_LIST) {
          const auto &list = arg->as<HIRElement>();
          if (list.elements) {
            for (const HIRNode *packedArg : *list.elements) {
              if (!writeArg(packedArg))
                return false;
            }
          }
        } else if (!writeArg(arg)) {
          return false;
        }
      }
    }
    character(')');
    return true;
  }
  case AST_LIST: {
    const auto &list = node->as<HIRElement>();
    if (!list.elements)
      return false;
    character('[');
    for (size_t i = 0; i < list.elements->size(); ++i) {
      if (i)
        text(", ");
      if (!writeExpression((*list.elements)[i]))
        return false;
    }
    character(']');
    return true;
  }
  case AST_INDEX:
  case AST_PTR_INDEX:
  case AST_PTR_SLOT_INDEX: {
    const auto &indexNode = node->as<HIRIndex>();
    if (!writeExpression(indexNode.target) || !indexNode.idx)
      return false;
    for (const HIRNode *index : *indexNode.idx) {
      character('[');
      if (!writeExpression(index))
        return false;
      character(']');
    }
    return true;
  }
  case AST_MEMBER: {
    const auto &memberAccess = node->as<HIRMemberAccess>();
    if (memberAccess.target &&
        memberAccess.target->kind == AST_UNOP &&
        memberAccess.target->as<HIRBinary>().op == OP_DEREF) {
      if (!writeExpression(memberAccess.target->as<HIRBinary>().left))
        return false;
      text("->");
    } else {
      if (!writeExpression(memberAccess.target))
        return false;
      character('.');
    }
    writeName(memberAccess.name.c_str());
    return true;
  }
  case AST_CLASS_INIT: {
    const auto &init = node->as<HIRClassInit>();
    if (init.name.empty() || !init.fields)
      return false;
    writeName(init.name.c_str());
    text(" { ");
    for (size_t i = 0; i < init.fields->size(); ++i) {
      if (i)
        text(", ");
      const Fields *field = (*init.fields)[i];
      if (!field || field->nodePtrKind != Fields::NodePtrKind::HIR ||
          !field->nodePtr.hirNode)
        return false;
      writeName(field->name.c_str());
      text(": ");
      if (!writeExpression(field->nodePtr.hirNode))
        return false;
    }
    text(" }");
    return true;
  }
  case AST_RANGE: {
    const auto &range = node->as<HIRRange>();
    if (!writeExpression(range.start))
      return false;
    text("..");
    if (!writeExpression(range.end))
      return false;
    if (range.step) {
      text("..");
      if (!writeExpression(range.step))
        return false;
    }
    return true;
  }
  case AST_IF: {
    const auto &ifStmt = node->as<HIRIf>();
    text("(");
    if (!writeExpression(ifStmt.cond))
      return false;
    text(" ? ");
    if (!writeExpression(ifStmt.thenBranch))
      return false;
    text(" : ");
    if (!writeExpression(ifStmt.elseBranch))
      return false;
    character(')');
    return true;
  }
  default:
    return false;
  }
}

} // namespace DesugaredSource
