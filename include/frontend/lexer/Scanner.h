#pragma once

#ifndef FLEX_SCANNER
#include "FlexLexer.h"
#endif
#include "frontend/parser/Parser.h"
#include "lexer/keywords.h"
#include "shared/structs.h"

#include <cstdio>
#include <iostream>
#include <vector>

#define VAL_TYPE_node ASTNode*
#define VAL_TYPE_datatype DataTypes
#define VAL(type, action) val->emplace<VAL_TYPE_##type>(action)

extern bool nonStaticType;
extern bool emitDesugaredSource;

using Tokens = Parser::token;
using TokenKind = Parser::symbol_kind_type;

#include <deque>
#include <string>

struct LexRecord {
  TokenKind token;
  std::string lexeme;
  SA::Location loc;
};

class Scanner : public yyFlexLexer {
  Parser::semantic_type *val = nullptr;
  Parser::location_type *loc = nullptr;
  SA::Location cursor{0, 0, 0, 0, 0, 0, nullptr};
  std::vector<SA::Location> openDelimPos;
  bool lexErrPending = false;

  std::deque<LexRecord> history_;
  static constexpr size_t kMaxHistory = 16;
  int parenDepth_ = 0;
  int braceDepth_ = 0;
  int bracketDepth_ = 0;

public:
  void recordToken(TokenKind token, const std::string &lexeme, const SA::Location &loc);
  const LexRecord *prevToken(size_t back = 1) const;
  int parenDepth() const { return parenDepth_; }
  int braceDepth() const { return braceDepth_; }
  int bracketDepth() const { return bracketDepth_; }

  explicit Scanner(std::istream &in = std::cin, std::ostream &out = std::cout,
                   bool keepCwd = true);

  int lex(Parser::semantic_type *value, Parser::location_type *location);
  int yylex() override;
  void setOpenDelimPos(const SA::Location *pos) { openDelimPos.push_back(*pos); }
  SA::Location getCursor() {
    return openDelimPos.empty() ? cursor : popOpenDelimPos();
  }
  void lexMarkErr() { lexErrPending = true; }
  bool lexTakeErr();

  static const SA::Keyword *findKeyword(const char *text, size_t len);
  static char *unescapeStr(const char *in, size_t in_len, size_t *out_len,
                           int *err_index, const char **err_msg);

  void beginToken();
  void finishTokenText();
  SA::Location tokenLoc() const;
  SA::Location popOpenDelimPos();
  static int convetHexToInt(unsigned char c);
  static bool isSingleChar(const char *bytes, size_t len);
};

int yylex(Parser::semantic_type *value, Parser::location_type *location,
          Scanner &scanner);
