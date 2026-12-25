/* Rule fragment included from parser.yy. */
fnBlock:
    SEMICOLON                   { $$ = static_cast<ASTNode *>(nullptr); }
    | exprStmt                 { $$ = $exprStmt; }
;

opt_ret_type:
    /* empty */                 { $$ = new SA::Type(VOID, nullptr); }
    | ARROW types      { $$ = $types; }
;

fnDef:
    fnPrefix IDENTIFIER LPAREN optParams RPAREN opt_ret_type fnBlock
    {
        $$ = newFn($IDENTIFIER->var, $optParams.params, $optParams.count, $opt_ret_type, $fnBlock, @$);
        setFnModifiers($$, $fnPrefix.isStatic, $fnPrefix.access, $fnPrefix.hasAccess);
        ast_free($IDENTIFIER);
    }
;

fnPrefix:
    FN { $$ = SA::Modifiers{}; }
    | FN modifiers { $$ = $modifiers; }
    | modifiers FN { $$ = $modifiers; }
    | modifiers[leading_modifiers] FN modifiers[trailing_modifiers] {
        if($leading_modifiers.hasAccess && $trailing_modifiers.hasAccess)
            panic(@$, PARSE_SYNTAX,
                  "A function can only have one access modifier");
        if($leading_modifiers.isStatic && $trailing_modifiers.isStatic)
            panic(@$, PARSE_SYNTAX, "Please use 'static' once");
        $$ = $leading_modifiers + $trailing_modifiers;
    }
;

modifiers:
    STATIC { $$ = SA::Modifiers{}; $$.isStatic = true; }
    | PUBLIC { $$ = SA::Modifiers{}; $$.access = ACCESS_PUBLIC; $$.hasAccess = true; }
    | PRIVATE  { $$ = SA::Modifiers{}; $$.access = ACCESS_PRIVATE; $$.hasAccess = true; }
    | PROTECTED  { $$ = SA::Modifiers{}; $$.access = ACCESS_PROTECTED; $$.hasAccess = true; }
    | modifiers[modifiers_so_far] STATIC {
        if($modifiers_so_far.isStatic)
            panic(@STATIC, PARSE_SYNTAX, "Please use 'static' once");
        $modifiers_so_far.isStatic = true; $$ = $modifiers_so_far;
    }
    | modifiers[modifiers_so_far] PUBLIC {
        checkAccessModifier($modifiers_so_far, @PUBLIC);
        $modifiers_so_far.access = ACCESS_PUBLIC; $modifiers_so_far.hasAccess = true; $$ = $modifiers_so_far;
    }
    | modifiers[modifiers_so_far] PRIVATE {
        checkAccessModifier($modifiers_so_far, @PRIVATE);
        $modifiers_so_far.access = ACCESS_PRIVATE; $modifiers_so_far.hasAccess = true; $$ = $modifiers_so_far;
    }
    | modifiers[modifiers_so_far] PROTECTED {
        checkAccessModifier($modifiers_so_far, @PROTECTED);
        $modifiers_so_far.access = ACCESS_PROTECTED; $modifiers_so_far.hasAccess = true; $$ = $modifiers_so_far;
    }
;

optParams:
    /* empty */                 
    { 
        SA::ParamList res{};
        res.params = static_cast<SA::Param*>(nullptr);
        res.count = 0;
        $$ = res; 
    }
    | params                    { $$ = $params; }
;

params:
    param {
        SA::ParamList res;
        res.count = 1;
        res.params = (SA::Param*)calloc(1, sizeof(SA::Param));
        res.params[0].name = strdup($param->var);
        res.params[0].type = $param->type;
        res.params[0].is_variadic = $param->is_variadic;
        ast_free($param);
        $$ = res;
    }
  | param COMMA params[remaining_params] {
        SA::ParamList res;
        res.count = $remaining_params.count + 1;
        res.params = (SA::Param*)calloc((size_t)res.count, sizeof(SA::Param));
        res.params[0].name = strdup($param->var);
        res.params[0].type = $param->type;
        res.params[0].is_variadic = $param->is_variadic;
        ast_free($param);
        for (int i = 0; i < $remaining_params.count; i++) res.params[i + 1] = $remaining_params.params[i];
        if ($remaining_params.params) free($remaining_params.params);
        $$ = res;
    }
;

param:
    MUT types param_tail {
        $param_tail->type = $param_tail->is_variadic ? new SA::Type(LIST, $types) : $types;
        $param_tail->type->ismut = true;
        $param_tail->ismut = true;
        $$ = $param_tail;
    }
    | types param_tail {
        $param_tail->type = $param_tail->is_variadic ? new SA::Type(LIST, $types) : $types;
        $param_tail->type->ismut = false;
        $param_tail->ismut = false;
        $$ = $param_tail;
    }
;

param_tail:
    IDENTIFIER {
        $IDENTIFIER->is_variadic = false;
        $$ = $IDENTIFIER;
    }
    | ELLIPSIS IDENTIFIER {
        $IDENTIFIER->is_variadic = true;
        $$ = $IDENTIFIER;
    }
;

return_stmt:
    RETURN expr                 { $$ = newRet($expr, @$); }
    | RETURN                    { $$ = newRet(nullptr, @RETURN); }
;

opt_args:
    /* empty */                 { $$ = static_cast<ASTNode *>(nullptr); }
    | args                      { $$ = $args; }
;

args:
    expr                                 { $$ = $expr; }
    | expr COMMA args[remaining_args]           { $$ = newSeq($expr, $remaining_args); }
;
