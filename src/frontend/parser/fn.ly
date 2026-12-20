fn_block_t:
    SEMICOLON                   { $$ = static_cast<ASTNode *>(nullptr); }
    | expr_stmt                 { $$ = $1; }
;

opt_ret_type:
    /* empty */                 { $$ = new SA::Type(VOID, nullptr); }
    | ARROW recursive_type      { $$ = $2; }
;

fn_def:
    fn_prefix IDENTIFIER LPAREN opt_params RPAREN opt_ret_type fn_block_t
    {
        $$ = newFn($2->var, $4.params, $4.count, $6, $7, @1 + @7);
        setFnModifiers($$, $1.isStatic, $1.access, $1.hasAccess);
        ast_free($2);
    }
;

fn_prefix:
    FN { $$ = SA::Modifiers{}; }
    | FN modifiers { $$ = $2; }
    | modifiers FN { $$ = $1; }
    | modifiers FN modifiers {
        if($1.hasAccess && $3.hasAccess)
            panic(@1 + @3, PARSE_SYNTAX,
                  "A function can only have one access modifier");
        if($1.isStatic && $3.isStatic)
            panic(@1 + @3, PARSE_SYNTAX, "Please use 'static' once");
        $$ = $1 + $3;
    }
;

modifiers:
    STATIC { $$ = SA::Modifiers{}; $$.isStatic = true; }
    | PUBLIC { $$ = SA::Modifiers{}; $$.access = ACCESS_PUBLIC; $$.hasAccess = true; }
    | PRIVATE  { $$ = SA::Modifiers{}; $$.access = ACCESS_PRIVATE; $$.hasAccess = true; }
    | PROTECTED  { $$ = SA::Modifiers{}; $$.access = ACCESS_PROTECTED; $$.hasAccess = true; }
    | modifiers STATIC {
        if($1.isStatic)
            panic(@2, PARSE_SYNTAX, "Please use 'static' once");
        $1.isStatic = true; $$ = $1;
    }
    | modifiers PUBLIC {
        checkAccessModifier($1, @2);
        $1.access = ACCESS_PUBLIC; $1.hasAccess = true; $$ = $1;
    }
    | modifiers PRIVATE {
        checkAccessModifier($1, @2);
        $1.access = ACCESS_PRIVATE; $1.hasAccess = true; $$ = $1;
    }
    | modifiers PROTECTED {
        checkAccessModifier($1, @2);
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
    MUT recursive_type param_tail {
        if ($2->kind == SA::PRIMITIVE && $2->base == ANY)
            panic(@1 + @3, PARSE_SYNTAX,
                  "function parameters with 'any' type is not allowed, use generics instead");
        $3->type = $3->is_variadic ? new SA::Type(LIST, $2) : $2;
        $3->type->ismut = true;
        $3->ismut = true;
        $$ = $3;
    }
    | recursive_type param_tail {
        if ($1->kind == SA::PRIMITIVE && $1->base == ANY)
            panic(@1 + @2, PARSE_SYNTAX,
                  "function parameters with 'any' type is not allowed, use generics instead");
        $2->type = $2->is_variadic ? new SA::Type(LIST, $1) : $1;
        $2->type->ismut = false;
        $2->ismut = false;
        $$ = $2;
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
