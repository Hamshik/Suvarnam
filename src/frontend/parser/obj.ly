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
    | class_ctor_prefix opt_ident LPAREN opt_params RPAREN fn_block_t
      {
          $$ = newFn("init", $4.params, $4.count,
                     new SA::Type(VOID, nullptr), $6, @1 + @6);
          setFnModifiers($$, $1.isStatic, $1.access, $1.hasAccess);
          markClassMethod($$, $2 ? $2->var : nullptr);
          ast_free($2);
      }
    | class_dtor_prefix opt_ident LPAREN RPAREN fn_block_t
      {
          $$ = newFn("del", nullptr, 0, new SA::Type(VOID, nullptr),
                     $5, @1 + @5);
          setFnModifiers($$, $1.isStatic, $1.access, $1.hasAccess);
          markClassMethod($$, $2 ? $2->var : nullptr);
          ast_free($2);
      }
    | PUBLIC COLON { $$ = newAccessLabel(ACCESS_PUBLIC, @1 + @2); }
    | PRIVATE COLON { $$ = newAccessLabel(ACCESS_PRIVATE, @1 + @2); }
    | PROTECTED COLON { $$ = newAccessLabel(ACCESS_PROTECTED, @1 + @2); }
;

class_ctor_prefix:
    fn_prefix NEW
    {
        if ($1.isStatic)
            panic(@1 + @2, PARSE_SYNTAX,
                  "A constructor cannot be static");
        $$ = $1;
        $$.isStatic = false;
    }
    | fn_prefix NEW modifiers
    {
        if ($1.isStatic || $3.isStatic)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A constructor cannot be static");
        if ($1.hasAccess && $3.hasAccess)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A constructor can only have one access modifier");
        $$ = $1;
        if ($3.hasAccess) {
            $$.access = $3.access;
            $$.hasAccess = true;
        }
        $$.isStatic = false;
    }
;

class_dtor_prefix:
    fn_prefix DEL
    {
        if ($1.isStatic)
            panic(@1 + @2, PARSE_SYNTAX,
                  "A destructor cannot be static");
        $$ = $1;
        $$.isStatic = false;
    }
    | fn_prefix DEL modifiers
    {
        if ($1.isStatic || $3.isStatic)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A destructor cannot be static");
        if ($1.hasAccess && $3.hasAccess)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A destructor can only have one access modifier");
        $$ = $1;
        if ($3.hasAccess) {
            $$.access = $3.access;
            $$.hasAccess = true;
        }
        $$.isStatic = false;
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

field:
    optional_modifiers LET recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($3, $5, $4->var, @1 + @6);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        ast_free($4);
    }
    | optional_modifiers LET IDENTIFIER ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $5, $3->var, @1 + @6);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        ast_free($3);
    }
    | optional_modifiers MUT recursive_type IDENTIFIER opt_field_default SEMICOLON
    {
        $$ = newField($3, $5, $4->var, @1 + @6);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        $$->ismut = true;
        ast_free($4);
    }
    | optional_modifiers MUT IDENTIFIER SEMICOLON
    {
        $$ = newField(nullptr, nullptr, $3->var, @1 + @4);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        $$->ismut = true;
        ast_free($3);
    }
    | optional_modifiers MUT IDENTIFIER ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $5, $3->var, @1 + @6);
        $$->field.isStatic = $1.isStatic;
        $$->field.access = $1.access;
        $$->field.hasExplicitAccess = $1.hasAccess;
        $$->ismut = true;
        ast_free($3);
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

opt_ident:
    /* empty */ { $$ = null(ASTNode *); }
    | IDENTIFIER { $$ = $1; }
;

enums:
    ENUM IDENTIFIER LBRACE enumIdents RBRACE    { $$ = newEnum($2, $4, @1 + @3); }
    | ENUM CLASS IDENTIFIER LBRACE enumClassIdents SEMICOLON classMembers RBRACE 
        { $$ = newEnum($3, $5, @1+@4, true, $7); }
;

enumIdent:
    IDENTIFIER opt_field_default { $$ = newEnumIdent($1, $2, @1 + @2); }
;

enumIdents:
    enumIdent                     { $$ = $1; }
    | enumIdents COMMA enumIdent  { $$ = newSeq($1, $3); }
;

enumClassIdent:
    IDENTIFIER LPAREN args RPAREN { $$ = newEnumClassIdent($1, $3, @1 + @4); }
    | IDENTIFIER                  { $$ = newEnumClassIdent($1, nullptr, @1); }
;

enumClassIdents:
    enumClassIdent                     { $$ = $1; }
    | enumClassIdents COMMA enumClassIdent  { $$ = newSeq($1, $3); }
;