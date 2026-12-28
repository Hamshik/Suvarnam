#include "frontend/lexer/Scanner.h"

#include "utils/utf-8_lib/utf8/unchecked.hpp"

Scanner::Scanner(std::istream &in, std::ostream &out, bool)
    : yyFlexLexer(&in, &out) {}

    // Convert external Parser::token::token_kind_type -> Parser::symbol_kind_type
// (Only needed for the kinds you check in history_ / depth counters, or use
// a switch matching your generated Parser.h.)
static yy::Parser::symbol_kind_type toSymbolKind(int tok) {
  using TK = Parser::token;
  using SK = yy::Parser::symbol_kind;
  switch (tok) {
    case TK::LPAREN:           return SK::S_LPAREN;
    case TK::RPAREN:           return SK::S_RPAREN;
    case TK::LSQUARE:          return SK::S_LSQUARE;
    case TK::RSQUARE:          return SK::S_RSQUARE;
    case TK::LBRACE:           return SK::S_LBRACE;
    case TK::RBRACE:           return SK::S_RBRACE;
    case TK::SEMICOLON:        return SK::S_SEMICOLON;
    case TK::IDENTIFIER:       return SK::S_IDENTIFIER;
    case TK::NUMBER:           return SK::S_NUMBER;
    case TK::STRING_LITERAL:   return SK::S_STRING_LITERAL;
    case TK::CHAR_LITERAL:     return SK::S_CHAR_LITERAL;
    case TK::RETURN:           return SK::S_RETURN; // or S_RET if that's your token name
    case TK::LET:              return SK::S_LET;
    case TK::MUT:              return SK::S_MUT;
    case TK::IF:               return SK::S_IF;
    case TK::FOR:              return SK::S_FOR;
    case TK::WHILE:            return SK::S_WHILE;
    default:                   return SK::S_YYEMPTY;
  }
}

int Scanner::lex(Parser::semantic_type *value, Parser::location_type *location) {
  val = value;
  loc = location;
  const int token = yylex();
  const SA::Location tokLoc = loc ? *loc : cursor;
  const std::string lexeme = (YYText() && YYLeng() > 0)
                                 ? std::string(YYText(), static_cast<size_t>(YYLeng()))
                                 : std::string();
  val = nullptr;
  loc = nullptr;

  if (token > 0 && token != Parser::token::LEX_ERROR) {
    const auto kind = toSymbolKind(token);
    recordToken(kind, lexeme, tokLoc);
  }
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

void Scanner::recordToken(TokenKind token, const std::string &lexeme,
                          const SA::Location &loc) {
  using SK = yy::Parser::symbol_kind;

  // Instead of: prev->kind == Tokens::LPAREN
  if (token == SK::S_LPAREN)  ++parenDepth_;
  if (token == SK::S_RPAREN)  --parenDepth_;
  if (token == SK::S_LBRACE)  ++braceDepth_;
  if (token == SK::S_RBRACE)  --braceDepth_;
  if (token == SK::S_LSQUARE) ++bracketDepth_;
  if (token == SK::S_RSQUARE) --bracketDepth_;

  if (history_.size() >= kMaxHistory)
    history_.pop_front();
  
  history_.push_back(LexRecord{token, lexeme, loc});
}

const LexRecord *Scanner::prevToken(size_t back) const {
  if (back == 0 || back > history_.size()) 
    return nullptr;
  
  return &history_[history_.size() - back];
}