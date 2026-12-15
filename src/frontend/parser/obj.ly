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
    | fn_def { $$ = $1; }
    | NEW IDENTIFIER LPAREN opt_params RPAREN fn_block_t
      {
          $$ = newFn("init", $4.params, $4.count,
                     new SA::Type(VOID, nullptr), $6, @1 + @6);
          markClassMethod($$, $2->var);
          ast_free($2);
      }
    | DEL IDENTIFIER LPAREN RPAREN fn_block_t
      {
          $$ = newFn("del", nullptr, 0, new SA::Type(VOID, nullptr),
                     $5, @1 + @5);
          markClassMethod($$, $2->var);
          ast_free($2);
      }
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
    optional_modifiers VAR recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($3, $5, $4->var, @1 + @6);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        ast_free($4);
    }
    | optional_modifiers VAR MUT recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($4, $6, $5->var, @1 + @7);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        $$->ismut = true;
        ast_free($5);
    }
;

optional_modifiers:
    /* empty */ { $$ = SA::Modifiers{}; }
    | modifiers { $$ = $1; }
;

opt_field_default:
    /* empty */                         { $$ = null(ASTNode*); }
    | ASSIGN expr                       { $$ = $2; }
;

