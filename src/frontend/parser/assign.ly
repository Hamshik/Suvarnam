assignment:
    /* Explicitly list IDENTIFIER for declarations to prevent shift/reduce ambiguity */
    LET recursive_type IDENTIFIER {
        panic(@1 + @3, SEM_OTHER_ERROR,
              logfMsg("immutable variable '%s' must be initialized",
                      $3->var));
        ast_free($3);
        $$ = null(ASTNode*);
    }
    | LET IDENTIFIER {
        panic(@1 + @2, SEM_OTHER_ERROR,
              logfMsg("immutable variable '%s' must be initialized",
                      $2->var));
        ast_free($2);
        $$ = null(ASTNode*);
    }
    | MUT recursive_type IDENTIFIER {
        ASTNode* id = $3;
        $$ = newAssign(id, newNull(@1 + @3), $2, true, @1 + @3, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    |
    LET recursive_type IDENTIFIER ASSIGN expr {
        if($2->kind == SA::PRIMITIVE && $2->base == ANY)
            panic(@2, PARSE_SYNTAX, "Having 'any' type in immutable variable is illgal, since it never changes its value nor types");
        if($5->kind == AST_NULL)
            panic(@1 + @5, PARSE_SYNTAX, "assigning null to immuatble variable, makes variable useless");
        ASTNode* id = $3;
        $$ = newAssign(id, $5, $2, false, @1 + @5, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | MUT recursive_type IDENTIFIER ASSIGN expr {
        ASTNode* id = $3;
        $$ = newAssign(id, $5, $2, true, @1 + @5, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | LET IDENTIFIER ASSIGN expr {
        if($4->kind == AST_NULL)
            panic(@1 + @4, PARSE_SYNTAX, "assigning null to immuatble variable, makes variable useless");
        ASTNode* id = $2;
        $$ = newAssign(id, $4, nullptr, false, @1 + @4, OP_ASSIGN);
        $$->assign.isDec = true;
    }
    | MUT IDENTIFIER ASSIGN expr {
        if($4->kind == AST_NULL)
            panic(@1 + @4, SEM_OTHER_ERROR, "assigning variable to nullptr is ambigous");
        ASTNode* id = $2;
        $$ = newAssign(id, $4, nonStaticType ? new SA::Type(ANY, nullptr) : nullptr, true, @1 + @4, OP_ASSIGN);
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
    expr assign_op expr {
        OP_kind_t op = $2;
        if ($1->kind == AST_INDEX)
            $1->index.islhs = true;
        $$ = newAssign($1, $3, nullptr, false, @1 + @3, op);
    }  %prec ASSIGN 
;
