#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <string_view>
#include <unordered_map>

#include "shared/enums.h"
#include "frontend/parser/Parser.h"

/*
 * The language keyword registry.  Keep this as the single source of truth for
 * words reserved by the lexer and for diagnostic syntax highlighting.
 */
namespace SA {


enum KeywordKind {
    KEYWORD,
    DATATYPE,
    BOOL_LITERAL,
};

struct Keyword {
    const char *text;
    KeywordKind kind;
    int token;
    DataTypes datatype;
    bool bool_value;
};

typedef Parser::token Tokens;

#define TOKEN_KEYWORD(word, token_name) \
    { word, { word, KEYWORD, token_name, UNKNOWN, false } }
#define TYPE_KEYWORD(word, type_name) \
    { word, { word, DATATYPE, Tokens::DATATYPES, type_name, false } }
#define BOOL_KEYWORD(word, value) \
    { word, { word, SA::BOOL_LITERAL, Tokens::BOOL_LITERAL, UNKNOWN, value } }

static const std::unordered_map<std::string_view, Keyword> keywords = {
    TOKEN_KEYWORD("import", Tokens::IMPORT),
    TOKEN_KEYWORD("else", Tokens::ELSE),
    TOKEN_KEYWORD("if", Tokens::IF),
    TOKEN_KEYWORD("for", Tokens::FOR),
    TOKEN_KEYWORD("let", Tokens::LET),
    TOKEN_KEYWORD("class", Tokens::CLASS),
    TOKEN_KEYWORD("new", Tokens::NEW),
    TOKEN_KEYWORD("del", Tokens::DEL),
    TOKEN_KEYWORD("pub", Tokens::PUBLIC),
    TOKEN_KEYWORD("public", Tokens::PUBLIC),
    TOKEN_KEYWORD("private", Tokens::PRIVATE),
    TOKEN_KEYWORD("protected", Tokens::PROTECTED),
    TOKEN_KEYWORD("static", Tokens::STATIC),
    TYPE_KEYWORD("i8", I8),
    TYPE_KEYWORD("i16", I16),
    TYPE_KEYWORD("i32", I32),
    TYPE_KEYWORD("i64", I64),
    TYPE_KEYWORD("i128", I128),
    TYPE_KEYWORD("u8", U8),
    TYPE_KEYWORD("u16", U16),
    TYPE_KEYWORD("u32", U32),
    TYPE_KEYWORD("u64", U64),
    TYPE_KEYWORD("u128", U128),
    TYPE_KEYWORD("f32", F32),
    TYPE_KEYWORD("f64", F64),
    TYPE_KEYWORD("f128", F128),
    TYPE_KEYWORD("uf32", UF32),
    TYPE_KEYWORD("uf64", UF64),
    TYPE_KEYWORD("uf128", UF128),
    TYPE_KEYWORD("str", STRINGS),
    TYPE_KEYWORD("char", CHARACTER),
    TYPE_KEYWORD("bool", BOOL),
    TYPE_KEYWORD("void", VOID),
    TYPE_KEYWORD("any", ANY),
    TOKEN_KEYWORD("while", Tokens::WHILE),
    TOKEN_KEYWORD("in", Tokens::IN),
    TOKEN_KEYWORD("break", Tokens::BREAK),
    TOKEN_KEYWORD("continue", Tokens::CONTINUE),
    BOOL_KEYWORD("true", true),
    BOOL_KEYWORD("false", false),
    TOKEN_KEYWORD("mut", Tokens::MUT),
    TOKEN_KEYWORD("var", Tokens::VAR),
    TOKEN_KEYWORD("fn", Tokens::FN),
    TOKEN_KEYWORD("ret", Tokens::RETURN),
    TOKEN_KEYWORD("return", Tokens::RETURN),
    TOKEN_KEYWORD("self", Tokens::IDENTIFIER),
    TOKEN_KEYWORD("null", Tokens::NULL_LITERAL),
    TOKEN_KEYWORD("nil", Tokens::NULL_LITERAL),
    TOKEN_KEYWORD("enum", Tokens::ENUM)
};
}
