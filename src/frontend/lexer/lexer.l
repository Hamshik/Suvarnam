%option c++ yyclass="Scanner" noyywrap nodefault
%{
#include "frontend/lexer/Scanner.h"
#define YY_USER_ACTION do { beginToken(); finishTokenText(); } while (false);
%}

%x COMMENT3

%%

"\357\273\277"               { /* skip BOM */ }
[ \t\r\n]+                   { /* skip whitespace */ }

"'''"                        {
    setOpenDelimPos(loc);
    BEGIN(COMMENT3);
}
<COMMENT3>"'''"               { BEGIN(INITIAL); }
<COMMENT3>\n                  { /* skip */ }
<COMMENT3>.                   { /* skip */ }
<COMMENT3><<EOF>>             {
    panic(
        getCursor(),
        LEX_UNCLOSED_COMMENT);
    lexMarkErr();
    return 0;
}

"''".*                       { /* skip single-line comments */ }

\"([^"\\\n]|\\.)*\"          {
    const char *inner = YYText() + 1;
    size_t inner_len = YYLeng() - 2;
    size_t out_len = 0;
    int err_i = -1;
    const char *err_msg = NULL;

    char *s = Scanner::unescapeStr(inner, inner_len, &out_len, &err_i, &err_msg);
    if (!s) {
        int off = (err_i >= 0) ? err_i : 0;
        panic(
            (SA::Location){
                loc->firstLn,
                loc->firstCol + 1 + off,
                loc->firstPos + 1 + off,
                0,0,0
            },
            LEX_INVALID_ESCAPE,
            err_msg);
        lexMarkErr();
        return Tokens::LEX_ERROR;
    }

    VAL(node, newStr(s, tokenLoc()));
    free(s);
    return Tokens::STRING_LITERAL;
}

\'([^\'\\\n]|\\.)+\'         {
    const char *inner = YYText() + 1;
    size_t inner_len = YYLeng() - 2;
    size_t out_len = 0;
    int err_i = -1;
    const char *err_msg = NULL;

    char *s = Scanner::unescapeStr(inner, inner_len, &out_len, &err_i, &err_msg);
    if (!s || out_len == 0) {
        int off = (err_i >= 0) ? err_i : 0;
        panic(
            (SA::Location){
                loc->firstLn,
                loc->firstCol + 1 + off,
                loc->firstPos + 1 + off,
                0,0,0
            },
            LEX_INVALID_ESCAPE,
            err_msg ? err_msg : "invalid character literal");
        free(s);
        lexMarkErr();
        return Tokens::LEX_ERROR;
    }

    VAL(node, newChar(s, out_len, tokenLoc()));
    free(s);
    return Tokens::CHAR_LITERAL;
}

#[a-zA-Z_][a-zA-Z0-9_]*     {
    const SA::Keyword *keyword = Scanner::findKeyword(YYText(), YYLeng());
    if (keyword && keyword->kind == SA::KEYWORD) return keyword->token;
    panic(*loc, LEX_UNKNOWN_CHAR, "unknown directive");
    lexMarkErr();
    return Tokens::LEX_ERROR;
}

[0-9]+(\.[0-9]+)? {
    VAL(node, newNum(YYText(), UNKNOWN, tokenLoc()));
    return Tokens::NUMBER;
}

\.[0-9]+ {
    char* buffer = (char*)calloc(1, YYLeng() + 2);
    snprintf(buffer, YYLeng() + 2, "0%s", YYText());
    VAL(node, newNum(buffer, UNKNOWN, tokenLoc()));
    free(buffer);
    return Tokens::NUMBER;
}

","                 { return Tokens::COMMA; }
"?"                 { return Tokens::QUESTION; }
"."                 { return Tokens::DOT; }
"++"                { return Tokens::INC; }
"--->"              { return Tokens::TRIPLE_DEREF_ARROW; }
"-->"               { return Tokens::DOUBLE_DEREF_ARROW; }
"->"                { return Tokens::ARROW; }
"--"                { return Tokens::DEC; }
":"                 { return Tokens::COLON; }
"::"                { return Tokens::SCOPE; }
"+"                 { return Tokens::PLUS; }
"-"                 { return Tokens::MINUS; }
"*"                 { return Tokens::STAR; }
"/"                 { return Tokens::SLASH; }
"%"                 { return Tokens::MOD; }
"^^"                { return Tokens::POWER; }
"["                 { return Tokens::LSQUARE; }
"]"                 { return Tokens::RSQUARE;}
"("                 { return Tokens::LPAREN;}
")"                 { return Tokens::RPAREN;}
"="                 { return Tokens::ASSIGN; }
"+="                { return Tokens::PLUS_ASSIGN; }
"-="                { return Tokens::MINUS_ASSIGN; }
"*="                { return Tokens::STAR_ASSIGN; }
"/="                { return Tokens::SLASH_ASSIGN; }
"%="                { return Tokens::MOD_ASSIGN; }
"^^="               { return Tokens::POWER_ASSIGN; }
";"                 { return Tokens::SEMICOLON; }
">>"                { return Tokens::RSHIFT; }
"<<"                { return Tokens::LSHIFT; }
"<<="               { return Tokens::LSHIFT_ASSIGN; }
">>="               { return Tokens::RSHIFT_ASSIGN; }
"&&"                { return Tokens::AND; }
"||"                { return Tokens::OR; }
"!"                 { return Tokens::NOT; }
"&"                 { return Tokens::AMP; }
"|"                 { return Tokens::PIPE; }
"^"                 { return Tokens::BITXOR; }
"~"                 { return Tokens::BITNOT; }
"=="                { return Tokens::EQ; }
"!="                { return Tokens::NEQ; }
"<="                { return Tokens::LE; }
">="                { return Tokens::GE; }
"<"                 { return Tokens::LT; }
">"                 { return Tokens::GT; }
"{"                 { setOpenDelimPos(loc); return Tokens::LBRACE; }
"}"                 { popOpenDelimPos(); return Tokens::RBRACE; }
".."                { return Tokens::DOT_DOT; }
"..."               { return Tokens::ELLIPSIS; }

[@a-zA-Z_][a-zA-Z0-9_]*|[a-zA-Z_] {
    const SA::Keyword *keyword = Scanner::findKeyword(YYText(), YYLeng());
    if (keyword) {
        if (keyword->kind == SA::KEYWORD) {
            if(keyword->token == Tokens::IDENTIFIER){
                VAL(node, newVar(YYText(), UNKNOWN, tokenLoc()));
                return Tokens::IDENTIFIER;
            }
            if (keyword->token == Tokens::NULL_LITERAL) {
                VAL(node, newNull(tokenLoc()));
                return Tokens::NULL_LITERAL;
            }
            return keyword->token;
        }
        if (keyword->kind == SA::DATATYPE) {          
            VAL(datatype, keyword->datatype);
            return keyword->token;
        }
        VAL(node, newBool(keyword->bool_value, tokenLoc()));
        return keyword->token;
    }
    VAL(node, newVar(YYText(), UNKNOWN, tokenLoc()));
    return Tokens::IDENTIFIER;
}

.                   {
    if (YYText()[0] == '\'' || YYText()[0] == '"') {
        panic(*loc, PARSE_SYNTAX, "unclosed quotation mark");
        lexMarkErr();
        return Tokens::LEX_ERROR;
    }
    unsigned char b0 = static_cast<unsigned char>(YYText()[0]);
    char detail[32];
    snprintf(detail, sizeof(detail), "0x%02X", b0);
    panic(*loc, LEX_UNKNOWN_CHAR, detail);
    lexMarkErr();
    return Tokens::LEX_ERROR;
}

<<EOF>>             {
    if (!openDelimPos.empty()) {
        panic(popOpenDelimPos(), PARSE_SYNTAX, "unexpected 'EOF', expected '}' instead");
        lexMarkErr();
        return Tokens::RBRACE;
    }
    return 0;
}
