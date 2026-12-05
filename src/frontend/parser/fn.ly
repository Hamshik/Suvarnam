fn_block_t:
    SEMICOLON                   { $$ = static_cast<ASTNode *>(nullptr); }
    | expr_stmt                 { $$ = $1; }
;

fn_def:
    fn_prefix recursive_type IDENTIFIER LPAREN opt_params RPAREN fn_block_t
    {
        $$ = newFn($3->var, $5.params, $5.count, $2, $7, @1 + @7);
        setFnModifiers($$, $1.isStatic, $1.access, $1.hasAccess);
        ast_free($3);
    }
    | fn_prefix IDENTIFIER LPAREN opt_params RPAREN fn_block_t
    {
        $$ = newFn($2->var, $4.params, $4.count,
                   new SA::Type(VOID, nullptr), $6, @1 + @6);
        setFnModifiers($$, $1.isStatic, $1.access, $1.hasAccess);
        ast_free($2);
    }
;

fn_prefix:
    FN { $$ = SA::FunctionModifiers{}; }
    | FN fn_modifiers { $$ = $2; }
    | fn_modifiers FN { $$ = $1; }
    | fn_modifiers FN fn_modifiers {
        if($1.hasAccess && $3.hasAccess)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A function can only have one access modifier");
        if($1.isStatic && $3.isStatic)
            panic(@1 + @3, PARSE_SYNTAX, "Please use 'static' once");
        $$ = $1 + $3;
    }
;

fn_modifiers:
    STATIC { $$ = SA::FunctionModifiers{}; $$.isStatic = true; }
    | PUBLIC { $$ = SA::FunctionModifiers{}; $$.access = ACCESS_PUBLIC; $$.hasAccess = true; }
    | PRIVATE  { $$ = SA::FunctionModifiers{}; $$.access = ACCESS_PRIVATE; $$.hasAccess = true; }
    | PROTECTED  { $$ = SA::FunctionModifiers{}; $$.access = ACCESS_PROTECTED; $$.hasAccess = true; }
    | fn_modifiers STATIC {
        if($1.isStatic)
            panic(@2, PARSE_SYNTAX, "Please use 'static' once");
        $1.isStatic = true; $$ = $1;
    }
    | fn_modifiers PUBLIC {
        checkFnModifier($1, @2);
        $1.access = ACCESS_PUBLIC; $1.hasAccess = true; $$ = $1;
    }
    | fn_modifiers PRIVATE {
        checkFnModifier($1, @2);
        $1.access = ACCESS_PRIVATE; $1.hasAccess = true; $$ = $1;
    }
    | fn_modifiers PROTECTED {
        checkFnModifier($1, @2);
        $1.access = ACCESS_PROTECTED; $1.hasAccess = true; $$ = $1;
    }
;

opt_params:
    /* empty */                 
    { 
        SA::ParamList res{};
        res.params = static_cast<SA::Param*>(nullptr);
        res.count = 0;
        $$ = res; 
    }
    | params                    { $$ = $1; }
;

params:
    param {
        SA::ParamList res;
        res.count = 1;
        res.params = (SA::Param*)calloc(1, sizeof(SA::Param));
        res.params[0].name = strdup($1->var);
        res.params[0].type = $1->type;
        res.params[0].is_variadic = $1->is_variadic;
        ast_free($1);
        $$ = res;
    }
  | param COMMA params {
        SA::ParamList res;
        res.count = $3.count + 1;
        res.params = (SA::Param*)calloc((size_t)res.count, sizeof(SA::Param));
        res.params[0].name = strdup($1->var);
        res.params[0].type = $1->type;
        res.params[0].is_variadic = $1->is_variadic;
        ast_free($1);
        for (int i = 0; i < $3.count; i++) res.params[i + 1] = $3.params[i];
        if ($3.params) free($3.params);
        $$ = res;
    }
;

param:
    VAR MUT recursive_type param_tail {
        if ($3->kind == SA::PRIMITIVE && $3->base == ANY)
            panic(@1 + @4, PARSE_SYNTAX,
                  "function parameters with 'any' type is not allowed, use generics instead");
        $4->type = $4->is_variadic ? new SA::Type(LIST, $3) : $3;
        $4->type->ismut = true;
        $4->ismut = true;
        $$ = $4;
    }
    | VAR recursive_type param_tail {
        if ($2->kind == SA::PRIMITIVE && $2->base == ANY)
            panic(@1 + @3, PARSE_SYNTAX,
                  "function parameters with 'any' type is not allowed, use generics instead");
        $3->type = $3->is_variadic ? new SA::Type(LIST, $2) : $2;
        $3->type->ismut = false;
        $3->ismut = false;
        $$ = $3;
    }
;

param_tail:
    IDENTIFIER {
        $1->is_variadic = false;
        $$ = $1;
    }
    | ELLIPSIS IDENTIFIER {
        $2->is_variadic = true;
        $$ = $2;
    }
;

return_stmt:
    RETURN expr                 { $$ = newRet($2, @1 + @2); }
    | RETURN                    { $$ = newRet(nullptr, @1); }
;

opt_args:
    /* empty */                 { $$ = static_cast<ASTNode *>(nullptr); }
    | args                      { $$ = $1; }
;

args:
    expr                                 { $$ = $1; }
    | expr COMMA args           { $$ = newSeq($1, $3); }
;
