structs:
    CLASS IDENTIFIER LBRACE fields opt_fns RBRACE
    {
        $$ = newClass($2->var, $4, $5, @1 + @5);
        ast_free($2);
    }
  | CLASS IDENTIFIER LBRACE opt_fns RBRACE
    {
        $$ = newClass($2->var, nullptr, $4, @1 + @5);
        ast_free($2);
    }
;

classInit:
    IDENTIFIER LBRACE classInitFields RBRACE
    {
        $$ = newClassInit($1->var, $3, @1 + @4);
        ast_free($1);
    }
;

classInitFields:
    /* empty */                         { $$ = null(ASTNode*); }
    | classInitField                { $$ = $1; }
    | classInitFields COMMA classInitField
                                        { $$ = newSeq($1, $3); }
    | classInitFields COMMA         { $$ = $1; }
;

classInitField:
    IDENTIFIER COLON expr
    {
        $$ = newField(nullptr, $3, $1->var, @1 + @3);
        ast_free($1);
    }
    | expr                              { $$ = $1; }
;

fields:
      field                                 { $$ = $1; }
    | fields field                          { $$ = newSeq($1, $2); }
;

field:
    VAR recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($2, $4, $3->var, @1 + @5);
        ast_free($3);
    }
    | VAR MUT recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($3, $5, $4->var, @1 + @6);
        $$->ismut = true;
        ast_free($4);
    }
;

opt_field_default:
    /* empty */                         { $$ = null(ASTNode*); }
    | ASSIGN expr                       { $$ = $2; }
;

opt_fns:
    /* empty */ { $$ = null(ASTNode*); }
    | fn_def opt_fns { $$ = $2 ? newSeq($1, $2) : $1; }
;
