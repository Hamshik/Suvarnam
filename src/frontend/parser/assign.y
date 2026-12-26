/* Rule fragment included from parser.yy. */
assignment:
    /* Explicitly list IDENTIFIER[id] for declarations to prevent shift/reduce ambiguity */
    LET types IDENTIFIER[id] {
        panic(@$, SEM_OTHER_ERROR,
              logfMsg("immutable variable '%s' must be initialized",
                      $id->var));
        ast_free($id);
        $$ = nullptr;
    }
    | LET IDENTIFIER[id] {
        panic(@$, SEM_OTHER_ERROR,
              logfMsg("immutable variable '%s' must be initialized",
                      $id->var));
        ast_free($id);
        $$ = nullptr;
    }
    | VAR types IDENTIFIER[id] {
        ASTNode* id = $id;
        $$ = newAssign(id, newNull(@$), $types, true, @$, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    |
    LET types IDENTIFIER[id] ASSIGN expr {
        if($types->kind == SA::PRIMITIVE && $types->base == ANY)
            panic(@types, PARSE_SYNTAX, "Having 'any' type in immutable variable is illgal, since it never changes its value nor types");
        if($expr->kind == AST_NULL)
            panic(@$, PARSE_SYNTAX, "assigning nullptr to immuatble variable, makes variable useless");
        ASTNode* id = $id;
        $$ = newAssign(id, $expr, $types, false, @$, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | VAR types IDENTIFIER[id] ASSIGN expr {
        ASTNode* id = $id;
        $$ = newAssign(id, $expr, $types, true, @$, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | LET IDENTIFIER[id] ASSIGN expr {
        if($expr->kind == AST_NULL)
            panic(@$, PARSE_SYNTAX, "assigning nullptr to immuatble variable, makes variable useless");
        ASTNode* id = $id;
        $$ = newAssign(id, $expr, nullptr, false, @$, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | VAR IDENTIFIER[id] ASSIGN expr {
        if($expr->kind == AST_NULL)
            panic(@$, SEM_OTHER_ERROR, "assigning variable to nullptr is ambigous");
        ASTNode* id = $id;
        $$ = newAssign(id, $expr, nullptr, true, @$, OP_ASSIGN);
        $$->assign.isDec = true;
    }
;

assign_op:
      ASSIGN        { $$ = OP_ASSIGN; }
    | PLUS_ASSIGN   { $$ = OP_PLUS_ASSIGN; }
    | MINUS_ASSIGN  { $$ = OP_MINUS_ASSIGN; }
    | STAR_ASSIGN   { $$ = OP_MUL_ASSIGN; }
    | SLASH_ASSIGN  { $$ = OP_DIV_ASSIGN; }
    | MOD_ASSIGN    { $$ = OP_MOD_ASSIGN; }
    | LSHIFT_ASSIGN { $$ = OP_LSHIFT_ASSIGN; }
    | RSHIFT_ASSIGN { $$ = OP_RSHIFT_ASSIGN; }
    | POWER_ASSIGN  { $$ = OP_POW_ASSIGN; }
;

assign_expr:
    expr[target] assign_op expr[value] {
        OP_kind_t op = $assign_op;
        if ($target->kind == AST_INDEX)
            $target->index.islhs = true;
        $$ = newAssign($target, $value, nullptr, false, @$, op);
    }  %prec ASSIGN 
;