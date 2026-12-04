structs:
    CLASS IDENTIFIER LBRACE classMembers RBRACE
    {
        $$ = newClass($2->var, $4, @1 + @5);
        ast_free($2);
    }
;

classMembers:
    /* empty */ { $$ = null(ASTNode*); }
    | classMember classMembers
      { $$ = $2 ? newSeq($1, $2) : $1; }
;

classMember:
    field { $$ = $1; }
    | static_field { $$ = $1; }
    | fn_def { $$ = $1; }
    | PUBLIC COLON { $$ = newAccessLabel(ACCESS_PUBLIC, @1 + @2); }
    | PRIVATE COLON { $$ = newAccessLabel(ACCESS_PRIVATE, @1 + @2); }
    | PROTECTED COLON { $$ = newAccessLabel(ACCESS_PROTECTED, @1 + @2); }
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

static_field:
    STATIC VAR recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($3, $5, $4->var, @1 + @6);
        $$->field.isStatic = true;
        ast_free($4);
    }
    | STATIC VAR MUT recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($4, $6, $5->var, @1 + @7);
        $$->field.isStatic = true;
        $$->ismut = true;
        ast_free($5);
    }
;

opt_field_default:
    /* empty */                         { $$ = null(ASTNode*); }
    | ASSIGN expr                       { $$ = $2; }
;

