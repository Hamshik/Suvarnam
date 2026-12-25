%skeleton "lalr1.cc"
%require "3.8"
%define api.parser.class {Parser}
%define api.value.type variant
%define api.location.type {SA::Location}
%define parse.error detailed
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
%token IF FOR WHILE MUT LET FN RETURN IMPORT CLASS NEW DEL
%token PUBLIC PRIVATE PROTECTED STATIC
%token CONTINUE BREAK ENUM

%token <DataTypes> DATATYPES
%token <ASTNode*> IDENTIFIER NUMBER STRING_LITERAL BOOL_LITERAL CHAR_LITERAL NULL_LITERAL

%type <OP_kind_t> assign_op
%type <ASTNode*> topLevelStmts block ifStmt for_stmt for_iterable while_stmt whileAssign import_stmt expr_stmts
%type <ASTNode*> fnDef param param_tail return_stmt opt_args args list_stmt exprStmt topLevelStmt index_stmt fnBlock
%type <ASTNode*> assign_expr import_list expr assignment program range structs field optFieldVal
%type <ASTNode*> enumIdents enumIdent enumClassIdents enumClassIdent enums classInit classInitFields classInitField standAloneExpr classMembers delExpr newExpr classMember optIdent
%type <bool> allocation_mutability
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
    /* empty */                 { $$ = null(ASTNode*); }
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
    | LEX_ERROR SEMICOLON       { scanner.lexTakeErr(); $$ = null(ASTNode*); }
    | LEX_ERROR                 { scanner.lexTakeErr(); $$ = null(ASTNode*); }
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
    /* empty */                 { $$ = null(ASTNode*); }
    | import_stmt import_list[anotherImports]
      {
          if (!$anotherImports) $$ = $import_stmt;
          else $$ = newSeq($import_stmt, $anotherImports);
      }    
;

expr_stmts:
    /* empty */                 { $$ = null(ASTNode*); }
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
        $$ = new SA::Type($DATATYPES, null(SA::Type*)); 
    }
    | IDENTIFIER {
        $$ = new SA::Type(new std::string($IDENTIFIER->var), null(SA::Type*));
        ast_free($IDENTIFIER);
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

void yy::Parser::error(const yy::Parser::location_type& location,
                       const std::string& message)
{
    panic(location, PARSE_SYNTAX, message.c_str());
}
