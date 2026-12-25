#include "frontend/lexer/Scanner.h"

#include "utils/utf-8_lib/utf8/unchecked.hpp"

Scanner::Scanner(std::istream &in, std::ostream &out, bool)
    : yyFlexLexer(&in, &out) {}

int Scanner::lex(Parser::semantic_type *value, Parser::location_type *location) {
  val = value;
  loc = location;
  const int token = yylex();
  val = nullptr;
  loc = nullptr;
  return token;
}

void Scanner::beginToken() {
  if (!loc)
    return;
  if (cursor.firstLn == 0) {
    cursor.firstLn = 1;
    cursor.firstCol = 1;
  }
  loc->firstLn = cursor.firstLn;
  loc->firstCol = cursor.firstCol;
  loc->firstPos = cursor.firstPos;
  loc->lastLn = loc->firstLn;
  loc->lastCol = loc->firstCol;
  loc->lastPos = loc->firstPos;
  loc->filename = file ? file->filename : nullptr;
}

void Scanner::finishTokenText() {
  if (!loc)
    return;
  const char *text = YYText();
  const int len = YYLeng();
  for (int i = 0; i < len; ++i) {
    loc->lastLn = cursor.firstLn;
    loc->lastCol = cursor.firstCol;
    loc->lastPos = cursor.firstPos;
    if (text[i] == '\n') {
      ++cursor.firstLn;
      cursor.firstCol = 1;
    } else {
      ++cursor.firstCol;
    }
    ++cursor.firstPos;
  }
  cursor.lastLn = cursor.firstLn;
  cursor.lastCol = cursor.firstCol;
  cursor.lastPos = cursor.firstPos;
}

SA::Location Scanner::tokenLoc() const {
  return loc ? *loc : cursor;
}

SA::Location Scanner::popOpenDelimPos() {
  if (openDelimPos.empty())
    return cursor;
  SA::Location result = openDelimPos.back();
  openDelimPos.pop_back();
  return result;
}

bool Scanner::lexTakeErr() {
  const bool pending = lexErrPending;
  lexErrPending = false;
  return pending;
}

int Scanner::convetHexToInt(unsigned char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return 10 + c - 'a';
  if (c >= 'A' && c <= 'F')
    return 10 + c - 'A';
  return -1;
}

bool Scanner::isSingleChar(const char *bytes, size_t len) {
  if (!bytes || !len)
    return false;
  const char *current = bytes;
  const char *end = bytes + len;
  if (utf8::find_invalid(current, end) != end)
    return false;
  utf8::unchecked::next(current);
  return current == end;
}

const SA::Keyword *Scanner::findKeyword(const char *text, size_t len) {
  if (!text)
    return nullptr;
  const auto keyword = SA::keywords.find(std::string_view{text, len});
  return keyword == SA::keywords.end() ? nullptr : &keyword->second;
}

int yylex(Parser::semantic_type *value, Parser::location_type *location,
          Scanner &scanner) {
  return scanner.lex(value, location);
}
