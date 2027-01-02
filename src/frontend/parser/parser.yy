%skeleton "lalr1.cc"
%require "3.8"
%define api.parser.class {Parser}
%define api.value.type variant
%define api.location.type {SA::Location}
%define parse.error custom
%define parse.lac full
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
%type <ASTNode*> for_error while_error if_error
%type <ASTNode*> block ifStmt for_stmt for_iterable while_stmt whileAssign import_stmt
%type <ASTNode*> fnDef param param_tail return_stmt list_stmt exprStmt topLevelStmt index_stmt fnBlock
%type <ASTNode*> assign_expr expr assignment program range structs field optFieldVal
%type <ASTNode*> enumIdent enumClassIdent enums classInit classInitField delExpr newExpr classMember optIdent
%type <std::vector<ASTNode*>*> topLevelStmts import_list expr_stmts optArgs args enumIdents enumClassIdents classInitFields classMembers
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
%include error.y

program:
    import_list topLevelStmts
    {
        auto *stmts = $import_list ? $import_list : new std::vector<ASTNode*>();
        if ($topLevelStmts) {
            stmts->insert(stmts->end(), $topLevelStmts->begin(), $topLevelStmts->end());
            delete $topLevelStmts;
        }
        $$ = newBlock(stmts, @$);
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
    | topLevelStmts[stmts] topLevelStmt
    {
        $$ = $stmts ? $stmts : new std::vector<ASTNode*>();
        if ($topLevelStmt) $$->push_back($topLevelStmt);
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
    | expr SEMICOLON            { $$ = $expr; }
    | for_error                 { $$ = $for_error; }
    | while_error               { $$ = $while_error; }
    | if_error                  { $$ = $if_error; }
;

opt_semi: /*empty*/
    | SEMICOLON
    ;

import_list:
    /* empty */                 { $$ = nullptr; }
    | import_list[imports] import_stmt
      {
          $$ = $imports ? $imports : new std::vector<ASTNode*>();
          if ($import_stmt) $$->push_back($import_stmt);
      }
;

expr_stmts:
    /* empty */                 { $$ = nullptr; }
    | expr_stmts[stmts] exprStmt
    {
        $$ = $stmts ? $stmts : new std::vector<ASTNode*>();
        if ($exprStmt) $$->push_back($exprStmt);
    }
;

import_stmt:
    IMPORT STRING_LITERAL
      {
          $$ = newImport($STRING_LITERAL->as<ASTLiteral>().raw.c_str(), @$);
      }
;

block:
    LBRACE expr_stmts RBRACE    { $$ = newBlock($expr_stmts, @$); }
;

ifStmt:
      IF LPAREN expr RPAREN exprStmt %prec LOWER_THAN_ELSE
        { $$ = newIf($expr, $exprStmt, NULL, @$); }
    | IF LPAREN expr RPAREN exprStmt[then] ELSE exprStmt[else_branch]
        { $$ = newIf($expr, $then, $else_branch, @$); }
;

types:
    DATATYPES {
        $$ = SA::currentArena().make<SA::Type>($DATATYPES, nullptr);
    }
    | IDENTIFIER[id] {
        $$ = SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>($id->as<std::string>()), nullptr);
        ast_free($id);
    }
    | types[innerType] LSQUARE optLsSize RSQUARE {
        $$ = SA::currentArena().make<SA::Type>(LIST, $innerType);
        $$->size = $optLsSize;
    }
    | types[innerType] AMP %prec AMP {
        if (pointerDepth($innerType) >= 3) {
            panic(@AMP, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else {
            $$ = SA::currentArena().make<SA::Type>(PTR, $innerType);
        }
    }
    | types[innerType] AND %prec AMP {
        if (pointerDepth($innerType) + 2 > 3) {
            panic(@AND, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else {
            SA::Type* firstPtr = SA::currentArena().make<SA::Type>(PTR, $innerType);
            $$ = SA::currentArena().make<SA::Type>(PTR, firstPtr);
        }
    }
;

%%
