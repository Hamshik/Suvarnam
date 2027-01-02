/* Rule fragment included from parser.yy. */
fnBlock:
    SEMICOLON                   { $$ = nullptr; }
    | exprStmt                 { $$ = $exprStmt; }
;

opt_ret_type:
    /* empty */                 { $$ = SA::currentArena().make<SA::Type>(VOID, nullptr); }
    | ARROW types      { $$ = $types; }
;

fnDef:
    fnPrefix IDENTIFIER[id] LPAREN optParams RPAREN opt_ret_type fnBlock
    {
        $$ = newFn($id->as<std::string>().c_str(), $optParams.params, $optParams.count, $opt_ret_type, $fnBlock, @$);
        setFnModifiers($$, $fnPrefix.isStatic, $fnPrefix.access, $fnPrefix.hasAccess);
        ast_free($id);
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
    | modifiers[_modifiers] STATIC {
        if($_modifiers.isStatic)
            panic(@STATIC, PARSE_SYNTAX, "Please use 'static' once");
        $_modifiers.isStatic = true; $$ = $_modifiers;
    }
    | modifiers[_modifiers] PUBLIC {
        checkAccessModifier($_modifiers, @PUBLIC);
        $_modifiers.access = ACCESS_PUBLIC; $_modifiers.hasAccess = true; $$ = $_modifiers;
    }
    | modifiers[_modifiers] PRIVATE {
        checkAccessModifier($_modifiers, @PRIVATE);
        $_modifiers.access = ACCESS_PRIVATE; $_modifiers.hasAccess = true; $$ = $_modifiers;
    }
    | modifiers[_modifiers] PROTECTED {
        checkAccessModifier($_modifiers, @PROTECTED);
        $_modifiers.access = ACCESS_PROTECTED; $_modifiers.hasAccess = true; $$ = $_modifiers;
    }
;

optParams:
    /* empty */                 
    { 
        SA::ParamList res{};
        res.params = nullptr;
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
        res.params[0].name = strdup($param->as<std::string>().c_str());
        res.params[0].type = $param->type;
        res.params[0].is_variadic = $param->is_variadic;
        ast_free($param);
        $$ = res;
    }
  | param COMMA params[_params] {
        SA::ParamList res;
        res.count = $_params.count + 1;
        res.params = (SA::Param*)calloc((size_t)res.count, sizeof(SA::Param));
        res.params[0].name = strdup($param->as<std::string>().c_str());
        res.params[0].type = $param->type;
        res.params[0].is_variadic = $param->is_variadic;
        ast_free($param);
        for (int i = 0; i < $_params.count; i++) res.params[i + 1] = $_params.params[i];
        if ($_params.params) free($_params.params);
        $$ = res;
    }
;

param:
    VAR types param_tail {
        $param_tail->type = $param_tail->is_variadic ? SA::currentArena().make<SA::Type>(LIST, $types) : $types;
        $param_tail->type->ismut = true;
        $param_tail->ismut = true;
        $$ = $param_tail;
    }
    | LET types param_tail {
        $param_tail->type = $param_tail->is_variadic ? SA::currentArena().make<SA::Type>(LIST, $types) : $types;
        $param_tail->type->ismut = true;
        $param_tail->ismut = false;
        $$ = $param_tail;
    }
;

param_tail:
    IDENTIFIER[id] {
        $id->is_variadic = false;
        $$ = $id;
    }
    | ELLIPSIS IDENTIFIER[id] {
        $id->is_variadic = true;
        $$ = $id;
    }
;

return_stmt:
    RETURN expr                 { $$ = newRet($expr, @$); }
    | RETURN                    { $$ = newRet(nullptr, @RETURN); }
;

optArgs:
    /* empty */                 { $$ = nullptr; }
    | args                      { $$ = $args; }
;

args:
    expr                                 { $$ = new std::vector<ASTNode*>{$expr}; }
    | args[_args] COMMA expr             { $$ = $_args; $$->push_back($expr); }
;
