%filenames Parser
%baseclass-preinclude "frontend/parser/parser_includes.hpp"
%ltype SA::Location
%lsp-needed
%print-tokens

%polymorphic
    node: ASTNode*;
    datatype: DataTypes;
    paramlist: SA::ParamList;
    idx_epr: SA::idxExpr*;
    fnmods: SA::Modifiers;
    mutability: bool;
    type: SA::Type*;
    size: size_t;
    op: OP_kind_t;

%token LEX_ERROR
%token RBRACE SEMICOLON COLON SCOPE IN COMMA ELLIPSIS
%token IF FOR WHILE MUT LET FN RETURN IMPORT CLASS NEW DEL
%token PUBLIC PRIVATE PROTECTED STATIC
%token CONTINUE BREAK ENUM

%token <datatype> DATATYPES
%token <node> IDENTIFIER NUMBER STRING_LITERAL BOOL_LITERAL CHAR_LITERAL NULL_LITERAL

%type <op> assign_op
%type <node>  top_level_stmts block body ifStmt for_stmt for_iterable while_stmt whileAssign import_stmt expr_stmts
%type <node>  fn_def param param_tail return_stmt opt_args args list_stmt expr_stmt top_level_stmt index_stmt fn_block_t
%type <node>  assign_expr import_list expr assignment program range structs field opt_field_default
%type <node>  enumIdents enumIdent enumClassIdents enumClassIdent enums classInit classInitFields classInitField standAloneExpr classMembers delExpr newExpr classMember opt_ident
%type <mutability> allocation_mutability
%type <fnmods> fn_prefix modifiers
%type <fnmods> optional_modifiers
%type <fnmods> class_ctor_prefix class_dtor_prefix
%type <paramlist> opt_params params
%type <type>  recursive_type opt_ret_type
%type <size>  opt_list_size
%type <idx_epr> indexing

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
%left LPAREN RPAREN LSQUARE RSQUARE
%left LBRACE
%left FOR_ITERABLE_END
%left DOT
%left ARROW DOUBLE_DEREF_ARROW TRIPLE_DEREF_ARROW

%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE
%nonassoc DOT_DOT

%start program


%%

%include expr.ly
%include fn.ly
%include list.ly
%include loops.ly
%include assign.ly
%include obj.ly

program:
    import_list top_level_stmts
    {
        if (!$1) $$ = $2;
        else if (!$2) $$ = $1;
        else $$ = newSeq($1, $2);
        root = $$;
    }
;

top_level_stmt:
    fn_def                      { $$ = $1; }
    | expr_stmt                 { $$ = $1; }
    | enums                     { $$ = $1; }
    | structs                   { $$ = $1; }
;

top_level_stmts:
    /* empty */                 { $$ = null(ASTNode*); }
    | top_level_stmt top_level_stmts
    {
        if (!$1) $$ = $2;
        else if (!$2) $$ = $1;
        else $$ = newSeq($1, $2);
    }
;

expr_stmt:
    assignment SEMICOLON        { $$ = $1; }
    | block                     { $$ = $1; }
    | return_stmt SEMICOLON     { $$ = $1; }
    | LEX_ERROR SEMICOLON       { scanner.lexTakeErr(); $$ = null(ASTNode*); }
    | LEX_ERROR                 { scanner.lexTakeErr(); $$ = null(ASTNode*); }
    | ifStmt                    { $$ = $1; }
    | for_stmt                  { $$ = $1; }
    | while_stmt                { $$ = $1; }
    | CONTINUE opt_semi         { $$ = newCont(@1); }
    | BREAK opt_semi            { $$ = newBreak(@1); }
    | assign_expr SEMICOLON     { $$ = $1; }
    | standAloneExpr SEMICOLON  { $$ = $1; }
;

opt_semi: /*empty*/
    | SEMICOLON
    ;

import_list:
    /* empty */                 { $$ = null(ASTNode*); }
    | import_stmt import_list
      {
          if (!$2) $$ = $1;
          else $$ = newSeq($1, $2);
      }    
;

expr_stmts:
    /* empty */                 { $$ = null(ASTNode*); }
    | expr_stmt expr_stmts
    {
        if (!$1) $$ = $2;
        else if (!$2) $$ = $1;
        else $$ = newSeq($1, $2);
    }
;

import_stmt:
    IMPORT STRING_LITERAL
      {
          $$ = newImport($2->literal.raw, @1 + @2);
      }
;

block:
    LBRACE expr_stmts RBRACE    { $$ = $2; }
;

ifStmt:
      IF LPAREN expr RPAREN expr_stmt %prec LOWER_THAN_ELSE
        { $$ = newIf($3, $5, NULL, @1 + @3); }
    | IF LPAREN expr RPAREN expr_stmt ELSE expr_stmt
        { $$ = newIf($3, $5, $7, @1 + @5); }
    
    | IF expr body %prec LOWER_THAN_ELSE
        { $$ = newIf($2, $3, NULL, @1 + @3); }
    | IF expr body ELSE expr_stmt
        { $$ = newIf($2, $3, $5, @1 + @5); }

;

recursive_type:
    DATATYPES {
        $$ = new SA::Type($1, null(SA::Type*)); 
    }
    | IDENTIFIER {
        $$ = new SA::Type(new std::string($1->var), null(SA::Type*));
        ast_free($1);
    }
    | recursive_type LSQUARE opt_list_size RSQUARE {
        $$ = new SA::Type(LIST, $1);
        $$->size = $3; 
    }
    | recursive_type AMP %prec AMP {
        if (pointerDepth($1) >= 3) {
            panic(@2, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else {
            $$ = new SA::Type(PTR, $1);
        }
    }
    | recursive_type AND %prec AMP {
        if (pointerDepth($1) + 2 > 3) {
            panic(@2, PARSE_SYNTAX, "Pointer types may have at most 3 levels");
            $$ = (SA::Type *)nullptr;
        } else if (!nonStaticType) {
            panic(@2, PARSE_SYNTAX,
                  "more than one-depth ptr is not allowed with non-static mode");
            $$ = (SA::Type *)nullptr;
        } else {
            SA::Type* firstPtr = new SA::Type(PTR, $1);
            $$ = new SA::Type(PTR, firstPtr);
        }
    }
;


body:
    COLON expr_stmt { $$ = $2; }
    | block           { $$ = $1; }
;
