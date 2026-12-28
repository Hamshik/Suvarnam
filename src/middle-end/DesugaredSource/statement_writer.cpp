#include "DesugaredSourceWriter.hpp"

#include <cstring>
#include <ostream>

namespace DesugaredSource {

bool Writer::write(const HIRNode *node) { return writeStatement(node, 0); }

void Writer::text(const char *value) {
  out_.write(value, static_cast<std::streamsize>(
                        std::char_traits<char>::length(value)));
}

void Writer::character(char value) { out_.put(value); }

void Writer::indent(size_t level) {
  for (size_t i = 0; i < level; ++i)
    text("    ");
}

bool Writer::writeBlock(const HIRNode *node, size_t level,
                        const HIRNode *trailingStatement) {
  text("{\n");
  if (node) {
    if (const auto *block = node->kind == AST_BLOCK ? node->tryAs<HIRBlock>() : nullptr;
        block && block->stmts) {
      for (const HIRNode *statement : *block->stmts) {
        if (!writeStatement(statement, level + 1))
          return false;
      }
    } else if (!writeStatement(node, level + 1)) {
      return false;
    }
  }
  if (trailingStatement && !writeStatement(trailingStatement, level + 1))
    return false;
  indent(level);
  character('}');
  return true;
}

bool Writer::writeBlock(const std::vector<HIRNode *> &statements,
                        size_t level) {
  text("{\n");
  for (const HIRNode *statement : statements) {
    if (!writeStatement(statement, level + 1))
      return false;
  }
  indent(level);
  character('}');
  return true;
}

bool Writer::writeStatement(const HIRNode *node, size_t level) {
  if (!node)
    return true;
  indent(level);
  switch (node->kind) {
  case AST_BLOCK: {
    const auto &block = node->as<HIRBlock>();
    if (!block.stmts)
      return true;
    for (const HIRNode *statement : *block.stmts) {
      if (!writeStatement(statement, level))
        return false;
    }
    return true;
  }
  case AST_ASSIGN: {
    const auto &assign = node->as<HIRAssign>();
    if (const auto *valueBlock =
            assign.value && assign.value->kind == AST_BLOCK
                ? assign.value->tryAs<HIRBlock>()
                : nullptr;
        valueBlock && valueBlock->stmts) {
      character('\n');
      const auto &statements = *valueBlock->stmts;
      for (const HIRNode *statement : statements) {
        if (!writeStatement(statement, level))
          return false;
      }
      indent(level);
      if (assign.isDec) {
        if (!node->hasMutableInfo || node->isMutable)
          text("mut");
        else
          text("let");
        if (node->isDynamic)
          text(" any");
        else if (node->type && node->type->base != UNKNOWN) {
          character(' ');
          if (!writeType(out_, node->type))
            return false;
        }
        character(' ');
      }
      if (!writeExpression(assign.target))
        return false;
      text(" = ");
      if (!statements.empty() &&
          statements.back()->kind == AST_VAR) {
        if (!writeExpression(statements.back()))
          return false;
      } else {
        return false;
      }
      text(";\n");
      return true;
    }
    if (assign.isDec) {
      if (!node->hasMutableInfo || node->isMutable)
        text("mut");
      else
        text("let");

      if (node->isDynamic) {
        text(" any");
      } else if (node->type && node->type->base != UNKNOWN) {
        character(' ');
        if (!writeType(out_, node->type))
          return false;
      }
      character(' ');
    }
    if (!writeExpression(assign.target))
      return false;
    if (assign.value) {
      text(" = ");
      if (!writeExpression(assign.value))
        return false;
    }
    text(";\n");
    return true;
  }
  case AST_FN: {
    const auto &fn = node->as<HIRFn>();
    text("fn ");
    if (fn.name.empty() || !fn.params || !fn.body)
      return false;
    writeName(fn.name.c_str());
    character('(');
    {
      bool first = true;
      for (const SA::Param *param : *fn.params) {
        if (!param || !param->name)
          return false;
        if (!first)
          text(", ");
        first = false;
        const SA::Type *paramType = param->type;
        if (param->is_variadic && paramType && paramType->base == LIST &&
            paramType->inner)
          paramType = paramType->inner;

        if (paramType && paramType->ismut)
          text("mut ");
        if (!writeType(out_, paramType))
          return false;
        character(' ');

        if (param->is_variadic)
          text("... ");
        writeName(param->name);
      }
    }
    character(')');
    if (node->type && node->type->base != VOID) {
      text(" -> ");
      if (!writeType(out_, node->type))
        return false;
    }
    character(' ');
    if (!writeBlock(*fn.body, level))
      return false;
    character('\n');
    return true;
  }
  case AST_RETURN: {
    const auto &ret = node->as<HIRRet>();
    if (const auto *valueBlock =
            ret.value && ret.value->kind == AST_BLOCK
                ? ret.value->tryAs<HIRBlock>()
                : nullptr;
        valueBlock && valueBlock->stmts) {
      character('\n');
      const auto &statements = *valueBlock->stmts;
      for (const HIRNode *statement : statements) {
        if (!writeStatement(statement, level))
          return false;
      }
      indent(level);
      text("ret ");
      if (!statements.empty() &&
          statements.back()->kind == AST_VAR) {
        if (!writeExpression(statements.back()))
          return false;
      } else {
        return false;
      }
      text(";\n");
      return true;
    }
    text("ret");
    if (ret.value) {
      character(' ');
      if (!writeExpression(ret.value))
        return false;
    }
    text(";\n");
    return true;
  }
  case AST_IF: {
    const auto &ifStmt = node->as<HIRIf>();
    text("if ");
    if (!writeExpression(ifStmt.cond))
      return false;
    character(' ');
    if (!writeBlock(ifStmt.thenBranch, level))
      return false;
    if (ifStmt.elseBranch) {
      text(" else ");
      if (!writeBlock(ifStmt.elseBranch, level))
        return false;
    }
    character('\n');
    return true;
  }
  case AST_WHILE: {
    const auto &whileLoop = node->as<HIRWhile>();
    text("while ");
    if (!writeExpression(whileLoop.cond))
      return false;
    if (whileLoop.expr) {
      text(" : ");
      if (!writeExpression(whileLoop.expr))
        return false;
    }
    character(' ');
    if (!writeBlock(whileLoop.body, level))
      return false;
    character('\n');
    return true;
  }
  case AST_CONTINUE:
    text("continue;\n");
    return true;
  case AST_BREAK:
    text("break;\n");
    return true;
  case AST_IMPORT:
    text("import ");
    if (!writeEscaped(out_, node->as<std::string>().c_str(), '"'))
      return false;
    text(";\n");
    return true;
  case AST_CLASS: {
    const auto &structDec = node->as<HIRStructDec>();
    if (structDec.name.empty() || !structDec.fields)
      return false;
    text("class ");
    writeName(structDec.name.c_str());
    text(" {\n");
    for (const Fields *field : *structDec.fields) {
      if (!field)
        return false;
      indent(level + 1);
      text(field->isMut ? "mut " : "let ");
      if (!writeType(out_, field->type))
        return false;
      character(' ');
      text(field->name.c_str());
      if (field->nodePtr.hirNode) {
        text(" = ");
        if (!writeExpression(field->nodePtr.hirNode))
          return false;
      }
      text(";\n");
    }
    indent(level);
    text("}\n");
    return true;
  }
  case AST_CALL:
    if (!writeExpression(node))
      return false;
    text(";\n");
    return true;
  case AST_UNOP:
  case AST_BINOP:
  case AST_VAR:
  case AST_NUM:
  case AST_STR:
  case AST_CHAR:
  case AST_BOOL:
  case AST_LIST:
  case AST_INDEX:
  case AST_MEMBER:
  case AST_CLASS_INIT:
  case AST_RANGE:
    if (!writeExpression(node))
      return false;
    text(";\n");
    return true;
  default:
    return false;
  }
}

} // namespace DesugaredSource
