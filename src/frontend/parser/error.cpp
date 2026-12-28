#include "ParserGenerated.h"
#include "lexer/Scanner.h"
#include <array>
#include <string>

namespace {

using Parser = yy::Parser;
using SymbolKind = Parser::symbol_kind_type;
using SK = yy::Parser::symbol_kind;

std::string tokenToLabel(SymbolKind k) {
  switch (k) {
  case SymbolKind::S_LPAREN:               return "(";
  case SymbolKind::S_RPAREN:               return ")";
  case SymbolKind::S_LBRACE:               return "{";
  case SymbolKind::S_RBRACE:               return "}";
  case SymbolKind::S_LSQUARE:              return "[";
  case SymbolKind::S_RSQUARE:              return "]";

  case SymbolKind::S_COMMA:                return ",";
  case SymbolKind::S_SEMICOLON:            return ";";
  case SymbolKind::S_COLON:                return ":";
  case SymbolKind::S_DOT:                  return ".";
  case SymbolKind::S_SCOPE:                return "::";
  case SymbolKind::S_ARROW:                return "->";
  case SymbolKind::S_DOUBLE_DEREF_ARROW:   return "=>";
  case SymbolKind::S_TRIPLE_DEREF_ARROW:   return "==>";
  case SymbolKind::S_ELLIPSIS:             return "...";
  case SymbolKind::S_DOT_DOT:              return "..";

  // Keywords (human-readable labels)
  case SymbolKind::S_IF:                   return "if";
  case SymbolKind::S_FOR:                  return "for";
  case SymbolKind::S_WHILE:                return "while";
  case SymbolKind::S_MUT:                  return "mut";
  case SymbolKind::S_LET:                  return "let";
  case SymbolKind::S_FN:                   return "fn";
  case SymbolKind::S_RETURN:               return "ret";
  case SymbolKind::S_IMPORT:               return "import";
  case SymbolKind::S_CLASS:                return "class";
  case SymbolKind::S_NEW:                  return "new";
  case SymbolKind::S_DEL:                  return "del";
  case SymbolKind::S_PUBLIC:               return "public";
  case SymbolKind::S_PRIVATE:              return "private";
  case SymbolKind::S_PROTECTED:            return "protected";
  case SymbolKind::S_STATIC:               return "static";
  case SymbolKind::S_CONTINUE:             return "continue";
  case SymbolKind::S_BREAK:                return "break";
  case SymbolKind::S_ENUM:                 return "enum";
  case SymbolKind::S_NULL_LITERAL:         return "null";

  // Literals / identifiers
  case SymbolKind::S_IDENTIFIER:           return "<identifier>";
  case SymbolKind::S_NUMBER:               return "<number>";
  case SymbolKind::S_STRING_LITERAL:       return "<string>";
  case SymbolKind::S_BOOL_LITERAL:         return "<bool>";
  case SymbolKind::S_CHAR_LITERAL:         return "<char>";
  case SymbolKind::S_DATATYPES:            return "<type>";

  // Compound assignment
  case SymbolKind::S_ASSIGN:               return "=";
  case SymbolKind::S_PLUS_ASSIGN:          return "+=";
  case SymbolKind::S_MINUS_ASSIGN:         return "-=";
  case SymbolKind::S_STAR_ASSIGN:          return "*=";
  case SymbolKind::S_SLASH_ASSIGN:         return "/=";
  case SymbolKind::S_MOD_ASSIGN:           return "%=";
  case SymbolKind::S_POWER_ASSIGN:         return "^=";
  case SymbolKind::S_LSHIFT_ASSIGN:        return "<<=";
  case SymbolKind::S_RSHIFT_ASSIGN:        return ">>=";

  // Operators
  case SymbolKind::S_PLUS:                 return "+";
  case SymbolKind::S_MINUS:                return "-";
  case SymbolKind::S_STAR:                 return "*";
  case SymbolKind::S_SLASH:                return "/";
  case SymbolKind::S_MOD:                  return "%";
  case SymbolKind::S_POWER:                return "^";
  case SymbolKind::S_OR:                   return "||";
  case SymbolKind::S_AND:                  return "&&";
  case SymbolKind::S_PIPE:                 return "|";
  case SymbolKind::S_BITXOR:               return "^";
  case SymbolKind::S_AMP:                  return "&";
  case SymbolKind::S_EQ:                   return "==";
  case SymbolKind::S_NEQ:                  return "!=";
  case SymbolKind::S_LT:                   return "<";
  case SymbolKind::S_LE:                   return "<=";
  case SymbolKind::S_GT:                   return ">";
  case SymbolKind::S_GE:                   return ">=";
  case SymbolKind::S_LSHIFT:               return "<<";
  case SymbolKind::S_RSHIFT:               return ">>";
  case SymbolKind::S_INC:                  return "++";
  case SymbolKind::S_DEC:                  return "--";
  case SymbolKind::S_NOT:                  return "!";
  case SymbolKind::S_BITNOT:               return "~";

  case SymbolKind::S_LEX_ERROR:            return "<lex-error>";
  case SymbolKind::S_YYEOF:                return "end of file";

  default:                                 return Parser::symbol_name(k);
  }
}

std::string extractLookaheadLexeme(const Parser::context &ctx) {
  const auto &lookahead = ctx.lookahead();
  const SymbolKind kind = lookahead.kind();

  if (kind == SymbolKind::S_YYEMPTY)
    return tokenToLabel(ctx.token());

  const auto &val = lookahead.value;
  switch (kind) {
  case SymbolKind::S_IDENTIFIER: {
    ASTNode *node = val.as<ASTNode *>();
    return (node && node->kind == AST_VAR && !node->as<std::string>().empty())
               ? node->as<std::string>()
               : tokenToLabel(kind);
  }
  case SymbolKind::S_NUMBER:
  case SymbolKind::S_STRING_LITERAL:
  case SymbolKind::S_BOOL_LITERAL:
  case SymbolKind::S_CHAR_LITERAL:
  case SymbolKind::S_NULL_LITERAL: {
    ASTNode *node = val.as<ASTNode *>();
    const auto *lit = node ? node->tryAs<ASTLiteral>() : nullptr;
    return (lit && !lit->raw.empty()) ? lit->raw : tokenToLabel(kind);
  }
  default:
    return tokenToLabel(kind);
  }
}

bool isExprEndToken(SymbolKind kind) {
  switch (kind) {
  case SK::S_RPAREN:
  case SK::S_RSQUARE:
  case SK::S_IDENTIFIER:
  case SK::S_NUMBER:
  case SK::S_STRING_LITERAL:
  case SK::S_CHAR_LITERAL:
  case SK::S_BOOL_LITERAL:
  case SK::S_NULL_LITERAL:
    return true;
  default:
    return false;
  }
}

bool isStatementStartToken(SymbolKind kind) {
  switch (kind) {
  case SK::S_RETURN: // swap if your generated enum uses S_RET
  case SK::S_LET:
  case SK::S_MUT:
  case SK::S_VAR:
  case SK::S_IF:
  case SK::S_FOR:
  case SK::S_WHILE:
  case SK::S_DATATYPES:
    return true;
  default:
    return false;
  }
}

const LexRecord *findPreviousCommittedToken(const Scanner &scanner,
                                            SymbolKind unexpected,
                                            size_t max_lookback = 4) {
  for (size_t i = 1; i <= max_lookback; ++i) {
    const LexRecord *rec = scanner.prevToken(i);
    if (!rec)
      break;
    if (rec->token != unexpected)
      return rec;
  }
  return scanner.prevToken(1);
}

SA::Location afterTokenLocation(const SA::Location &token_loc) {
  SA::Location next = token_loc;
  next.firstLn = token_loc.lastLn;
  next.firstCol = token_loc.lastCol + 1;
  next.firstPos = token_loc.lastPos + 1;
  next.lastLn = next.firstLn;
  next.lastCol = next.firstCol;
  next.lastPos = next.firstPos;
  return next;
}

std::string formatExpectedTokens(const Parser::context &ctx,
                                 SymbolKind unexpected) {
  constexpr size_t kMaxExpected = 6;
  std::array<SymbolKind, kMaxExpected> expected{};
  const int count = ctx.expected_tokens(expected.data(), kMaxExpected);

  std::string msg;
  if (ctx.lookahead().kind() != SK::S_YYEMPTY)
    msg += "unexpected '" + tokenToLabel(unexpected) + "'";

  if (count <= 0)
    return msg;

  msg += msg.empty() ? "expecting " : ", expecting ";
  for (int i = 0; i < count; ++i) {
    if (i > 0)
      msg += (i == count - 1) ? " or " : ", ";
    msg += "'" + tokenToLabel(expected[static_cast<size_t>(i)]) + "'";
  }
  return msg;
}

bool emitOnceOnLine(SyntaxDiagState &state, size_t line,
                    const SA::Location &loc, const std::string &message) {
  if (!state.shouldEmit(static_cast<int>(line)))
    return false;
  panic(loc, PARSE_SYNTAX, message);
  return true;
}

bool tryReportMissingSemicolon(const Scanner &scanner, SyntaxDiagState &state,
                               const SA::Location &loc,
                               SymbolKind unexpected) {
  const LexRecord *prev = findPreviousCommittedToken(scanner, unexpected);
  if (!prev)
    return false;

  if (!isExprEndToken(prev->token) || !isStatementStartToken(unexpected))
    return false;

  if (prev->loc.lastLn >= loc.firstLn)
    return false;

  return emitOnceOnLine(state, prev->loc.lastLn, afterTokenLocation(prev->loc),
                        "missing ';' at end of assignment or expression");
}

bool tryReportBareTypeDeclaration(const Parser::context &ctx,
                                 SyntaxDiagState &state,
                                 const SA::Location &loc,
                                 SymbolKind unexpected) {
  if (unexpected != SK::S_DATATYPES)
    return false;

  const std::string label = (ctx.lookahead().kind() != SK::S_YYEMPTY)
                                ? tokenToLabel(unexpected)
                                : std::string("<type>");
  const std::string message =
      "unexpected '" + label +
      "'; variable declarations must start with 'let' or 'var'";
  return emitOnceOnLine(state, loc.firstLn, loc, message);
}

bool tryReportUnclosedParen(const Scanner &scanner, SyntaxDiagState &state,
                           const SA::Location &loc, SymbolKind unexpected) {
  const bool at_boundary =
      unexpected == SK::S_RBRACE || unexpected == SK::S_YYEOF;
  if (!at_boundary || scanner.parenDepth() <= 0)
    return false;

  return emitOnceOnLine(state, loc.firstLn, loc,
                        "unclosed '(' earlier in expression or statement");
}

} // namespace

void yy::Parser::error(const location_type &loc, const std::string &msg) {
  panic(loc, PARSE_SYNTAX, msg);
}

std::string readableLexeme(const yy::Parser::context &ctx) {
  return extractLookaheadLexeme(ctx);
}

void yy::Parser::report_syntax_error(const context &ctx) const {
  static SyntaxDiagState diag_state;

  const SA::Location loc = ctx.location();
  const symbol_kind_type unexpected = ctx.token();

  if (tryReportMissingSemicolon(scanner, diag_state, loc, unexpected))
    return;
  if (tryReportBareTypeDeclaration(ctx, diag_state, loc, unexpected))
    return;
  if (tryReportUnclosedParen(scanner, diag_state, loc, unexpected))
    return;

  const std::string fallback = formatExpectedTokens(ctx, unexpected);
  emitOnceOnLine(diag_state, loc.firstLn, loc, fallback);
}