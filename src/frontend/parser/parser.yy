%skeleton "lalr1.cc"
%require "3.8"
%define api.parser.class {Parser}
%define api.value.type variant
%define api.location.type {SA::Location}
%define parse.error custom
%locations


%code requires {
    #include "frontend/parser/parser_includes.hpp"
    #include "utils/error_handler/error.h"
    class Scanner;
}

%code {
    #include "frontend/lexer/Scanner.h"
}

%code top {
    #define YYLLOC_DEFAULT(Current, Rhs, N)                              \
        do {                                                             \
            if (N)                                                       \
                (Current) = YYRHSLOC(Rhs, 1) + YYRHSLOC(Rhs, N);         \
            else                                                         \
                (Current) = YYRHSLOC(Rhs, 0);                            \
        } while (false)
}

%parse-param { Scanner& scanner }
%lex-param { Scanner& scanner }

%code provides {
    int yylex(yy::Parser::semantic_type* value, yy::Parser::location_type* location,
              Scanner& scanner);
}

%token LEX_ERROR
%token RBRACE SEMICOLON COLON SCOPE IN COMMA ELLIPSIS
%token IF FOR WHILE MUT VAR LET FN RETURN IMPORT CLASS NEW DEL
%token PUBLIC PRIVATE PROTECTED STATIC
%token CONTINUE BREAK ENUM

%token <DataTypes> DATATYPES
%token <ASTNode*> IDENTIFIER NUMBER STRING_LITERAL BOOL_LITERAL CHAR_LITERAL NULL_LITERAL

%type <OP_kind_t> assign_op
%type <ASTNode*> topLevelStmts block ifStmt for_stmt for_iterable while_stmt whileAssign import_stmt expr_stmts
%type <ASTNode*> fnDef param param_tail return_stmt optArgs args list_stmt exprStmt topLevelStmt index_stmt fnBlock
%type <ASTNode*> assign_expr import_list expr assignment program range structs field optFieldVal 
%type <ASTNode*> enumIdents enumIdent enumClassIdents enumClassIdent enums classInit classInitFields classInitField standAloneExpr classMembers delExpr newExpr classMember optIdent
%type <bool> isMut
%type <SA::Modifiers> fnPrefix modifiers optModifiers classCtorPrefix classDtorPrefix
%type <SA::ParamList> optParams params
%type <SA::Type*> types opt_ret_type
%type <size_t> optLsSize
%type <SA::idxExpr*> indexing

%right ASSIGN PLUS_ASSIGN MINUS_ASSIGN STAR_ASSIGN SLASH_ASSIGN MOD_ASSIGN POWER_ASSIGN LSHIFT_ASSIGN RSHIFT_ASSIGN
%right QUESTION
%left OR
%left AND
%left PIPE
%left BITXOR
%left AMP
%left EQ NEQ
%left LT LE GT GE
%left LSHIFT RSHIFT
%left PLUS MINUS
%left STAR SLASH MOD
%right POWER
%left INC DEC 
%left NOT BITNOT
%right DEL
%left LSQUARE RSQUARE
%left LBRACE
%left FOR_ITERABLE_END
%left DOT
%left ARROW DOUBLE_DEREF_ARROW TRIPLE_DEREF_ARROW
%left LPAREN RPAREN

%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE
%nonassoc DOT_DOT

%start program


%%

%include expr.y
%include fn.y
%include list.y
%include loops.y
%include assign.y
%include obj.y

program:
    import_list topLevelStmts
    {
        if (!$import_list) $$ = $topLevelStmts;
        else if (!$topLevelStmts) $$ = $import_list;
        else $$ = newSeq($import_list, $topLevelStmts);
        root = $$;
    }
;

topLevelStmt:
    fnDef                      { $$ = $fnDef; }
    | exprStmt                 { $$ = $exprStmt; }
    | enums                     { $$ = $enums; }
    | structs                   { $$ = $structs; }
;

topLevelStmts:
    /* empty */                 { $$ = nullptr; }
    | topLevelStmt topLevelStmts[anotherStmt]
    {
        if (!$topLevelStmt) $$ = $anotherStmt;
        else if (!$anotherStmt) $$ = $topLevelStmt;
        else $$ = newSeq($topLevelStmt, $anotherStmt);
    }
;

exprStmt:
    assignment SEMICOLON        { $$ = $assignment; }
    | block                     { $$ = $block; }
    | return_stmt SEMICOLON     { $$ = $return_stmt; }
    | LEX_ERROR SEMICOLON       { scanner.lexTakeErr(); $$ = nullptr; }
    | LEX_ERROR                 { scanner.lexTakeErr(); $$ = nullptr; }
    | ifStmt                    { $$ = $ifStmt; }
    | for_stmt                  { $$ = $for_stmt; }
    | while_stmt                { $$ = $while_stmt; }
    | CONTINUE opt_semi         { $$ = newCont(@$); }
    | BREAK opt_semi            { $$ = newBreak(@$); }
    | assign_expr SEMICOLON     { $$ = $assign_expr; }
    | standAloneExpr SEMICOLON  { $$ = $standAloneExpr; }
;

opt_semi: /*empty*/
    | SEMICOLON
    ;

import_list:
    /* empty */                 { $$ = nullptr; }
    | import_stmt import_list[anotherImports]
      {
          if (!$anotherImports) $$ = $import_stmt;
          else $$ = newSeq($import_stmt, $anotherImports);
      }    
;

expr_stmts:
    /* empty */                 { $$ = nullptr; }
    | exprStmt expr_stmts[anotherStmt]
    {
        if (!$exprStmt) $$ = $anotherStmt;
        else if (!$anotherStmt) $$ = $exprStmt;
        else $$ = newSeq($exprStmt, $anotherStmt);
    }
;

import_stmt:
    IMPORT STRING_LITERAL
      {
          $$ = newImport($STRING_LITERAL->literal.raw, @$);
      }
;

block:
    LBRACE expr_stmts RBRACE    { $$ = $expr_stmts; }
;

ifStmt:
      IF LPAREN expr RPAREN exprStmt %prec LOWER_THAN_ELSE
        { $$ = newIf($expr, $exprStmt, NULL, @$); }
    | IF LPAREN expr RPAREN exprStmt[then] ELSE exprStmt[else_branch]
        { $$ = newIf($expr, $then, $else_branch, @$); }
;

types:
    DATATYPES {
        $$ = new SA::Type($DATATYPES, nullptr); 
    }
    | IDENTIFIER[id] {
        $$ = new SA::Type(new std::string($id->var), nullptr);
        ast_free($id);
    }
    | types[innerType] LSQUARE optLsSize RSQUARE {
        $$ = new SA::Type(LIST, $innerType);
        $$->size = $optLsSize; 
    }
    | types[innerType] AMP %prec AMP {
        if (pointerDepth($innerType) >= 3) {
            panic(@AMP, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else {
            $$ = new SA::Type(PTR, $innerType);
        }
    }
    | types[innerType] AND %prec AMP {
        if (pointerDepth($innerType) + 2 > 3) {
            panic(@AND, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else if (!nonStaticType) {
            panic(@AND, PARSE_SYNTAX,
                  "more than one-depth ptr is not allowed with non-static mode");
            $$ = (SA::Type *)nullptr;
        } else {
            SA::Type* firstPtr = new SA::Type(PTR, $innerType);
            $$ = new SA::Type(PTR, firstPtr);
        }
    }
;

%%

static std::string tokenToSymbol(yy::Parser::symbol_kind_type k)
{
    using K = yy::Parser::symbol_kind_type;

    switch (k)
    {
        case K::S_LPAREN:   return "(";
        case K::S_RPAREN:   return ")";
        case K::S_LBRACE:   return "{";
        case K::S_RBRACE:   return "}";
        case K::S_LSQUARE:  return "[";
        case K::S_RSQUARE:  return "]";

        case K::S_COMMA:      return ",";
        case K::S_SEMICOLON:  return ";";
        case K::S_COLON:      return ":";
        case K::S_DOT:        return ".";
        case K::S_SCOPE:      return "::";
        case K::S_ARROW:      return "->";
        case K::S_DOUBLE_DEREF_ARROW: return "=>";
        case K::S_TRIPLE_DEREF_ARROW: return "==>";

        case K::S_ELLIPSIS: return "...";

        // Keywords
        case K::S_IF:       return "if";
        case K::S_FOR:      return "for";
        case K::S_WHILE:    return "while";
        case K::S_MUT:      return "mut";
        case K::S_VAR:      return "var";
        case K::S_LET:      return "let";
        case K::S_FN:       return "fn";
        case K::S_RETURN:   return "return";
        case K::S_IMPORT:   return "import";
        case K::S_CLASS:    return "class";
        case K::S_NEW:      return "new";
        case K::S_DEL:      return "del";

        case K::S_PUBLIC:    return "public";
        case K::S_PRIVATE:   return "private";
        case K::S_PROTECTED: return "protected";
        case K::S_STATIC:    return "static";

        case K::S_CONTINUE: return "continue";
        case K::S_BREAK:    return "break";
        case K::S_ENUM:     return "enum";

        // Literals / identifiers
        case K::S_IDENTIFIER:     return "<identifier>";
        case K::S_NUMBER:         return "<number>";
        case K::S_STRING_LITERAL: return "<string>";
        case K::S_BOOL_LITERAL:   return "<bool>";
        case K::S_CHAR_LITERAL:   return "<char>";
        case K::S_NULL_LITERAL:   return "null";

        // Operators
        case K::S_ASSIGN:        return "=";
        case K::S_PLUS_ASSIGN:   return "+=";
        case K::S_MINUS_ASSIGN:  return "-=";
        case K::S_STAR_ASSIGN:   return "*=";
        case K::S_SLASH_ASSIGN:  return "/=";
        case K::S_MOD_ASSIGN:    return "%=";
        case K::S_POWER_ASSIGN:  return "^=";
        case K::S_LSHIFT_ASSIGN: return "<<=";
        case K::S_RSHIFT_ASSIGN: return ">>=";

        case K::S_PLUS:   return "+";
        case K::S_MINUS:  return "-";
        case K::S_STAR:   return "*";
        case K::S_SLASH:  return "/";
        case K::S_MOD:    return "%";
        case K::S_POWER:  return "^";

        case K::S_OR:     return "||";
        case K::S_AND:    return "&&";
        case K::S_PIPE:   return "|";
        case K::S_BITXOR: return "^";
        case K::S_AMP:    return "&";

        case K::S_EQ:     return "==";
        case K::S_NEQ:    return "!=";
        case K::S_LT:     return "<";
        case K::S_LE:     return "<=";
        case K::S_GT:     return ">";
        case K::S_GE:     return ">=";

        case K::S_LSHIFT: return "<<";
        case K::S_RSHIFT: return ">>";

        case K::S_INC:    return "++";
        case K::S_DEC:    return "--";
        case K::S_NOT:    return "!";
        case K::S_BITNOT: return "~";

        case K::S_DOT_DOT: return "..";

        case K::S_LEX_ERROR: return "<lex-error>";

        default:
            return yy::Parser::symbol_name(k); // fallback to Bison's name
    }
}

void yy::Parser::report_syntax_error(const context& ctx) const
{
    auto loc = ctx.location();
    auto unexpected = ctx.token();

    std::string msg;

    msg += "unexpected ";
    msg += symbol_name(unexpected);

    // Expected tokens
    {
        symbol_kind_type expected[16];
        int n = ctx.expected_tokens(expected, 16);

        if (n > 0) {
            msg += ", expecting ";
            for (int i = 0; i < n; ++i) {
                if (i) msg += " or ";
                msg += symbol_name(expected[i]);
            }
        }
    }

    panic(loc, PARSE_SYNTAX, msg);
}

