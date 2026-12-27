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
%type <ASTNode*> topLevelStmts block ifStmt for_stmt for_iterable while_stmt whileAssign import_stmt expr_stmts
%type <ASTNode*> fnDef param param_tail return_stmt optArgs args list_stmt exprStmt topLevelStmt index_stmt fnBlock
%type <ASTNode*> assign_expr import_list expr assignment program range structs field optFieldVal 
%type <ASTNode*> enumIdents enumIdent enumClassIdents enumClassIdent enums classInit classInitFields classInitField classMembers delExpr newExpr classMember optIdent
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
        } else {
            SA::Type* firstPtr = new SA::Type(PTR, $innerType);
            $$ = new SA::Type(PTR, firstPtr);
        }
    }
;

%%
