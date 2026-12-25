/* Rule fragment included from parser.yy. */
allocation_mutability:
    /* empty */ { $$ = true; }
    | NOT MUT  { $$ = false; }
;

expr:
    NUMBER                      { $$ = $NUMBER; }
    | IDENTIFIER                { $$ = $IDENTIFIER; }
    | STRING_LITERAL            { $$ = $STRING_LITERAL; }
    | CHAR_LITERAL              { $$ = $CHAR_LITERAL; }
    | BOOL_LITERAL              { $$ = $BOOL_LITERAL; }
    | NULL_LITERAL              { $$ = $NULL_LITERAL; }

    | expr[lhs] PLUS expr[rhs]            { $$ = newBinop($lhs, $rhs, @$, OP_ADD); }
    | expr[lhs] MINUS expr[rhs]           { $$ = newBinop($lhs, $rhs, @$, OP_SUB); }
    | expr[lhs] STAR expr[rhs]            { $$ = newBinop($lhs, $rhs, @$, OP_MUL); }
    | expr[lhs] SLASH expr[rhs]           { $$ = newBinop($lhs, $rhs, @$, OP_DIV); }
    | expr[lhs] MOD expr[rhs]             { $$ = newBinop($lhs, $rhs, @$, OP_MOD); }
    | expr[lhs] POWER expr[rhs]           { $$ = newBinop($lhs, $rhs, @$, OP_POW); }

    | expr[lhs] LSHIFT expr[rhs]          { $$ = newBinop($lhs, $rhs, @$, OP_LSHIFT); }
    | expr[lhs] RSHIFT expr[rhs]          { $$ = newBinop($lhs, $rhs, @$, OP_RSHIFT); }

    | expr[lhs] AMP expr[rhs]             { $$ = newBinop($lhs, $rhs, @$, OP_BITAND); }
    | expr[lhs] BITXOR expr[rhs]          { $$ = newBinop($lhs, $rhs, @$, OP_BITXOR); }
    | expr[lhs] PIPE expr[rhs]            { $$ = newBinop($lhs, $rhs, @$, OP_BITOR); }

    | expr[lhs] AND expr[rhs]             { $$ = newBinop($lhs, $rhs, @$, OP_AND); }
    | expr[lhs] OR expr[rhs]              { $$ = newBinop($lhs, $rhs, @$, OP_OR); }

    | expr[lhs] EQ expr[rhs]              { $$ = newComparisonExpr($lhs, $rhs, @$, OP_EQ); }
    | expr[lhs] NEQ expr[rhs]             { $$ = newComparisonExpr($lhs, $rhs, @$, OP_NEQ); }
    | expr[lhs] LT expr[rhs]              { $$ = newComparisonExpr($lhs, $rhs, @$, OP_LT); }
    | expr[lhs] LE expr[rhs]              { $$ = newComparisonExpr($lhs, $rhs, @$, OP_LE); }
    | expr[lhs] GT expr[rhs]              { $$ = newComparisonExpr($lhs, $rhs, @$, OP_GT); }
    | expr[lhs] GE expr[rhs]              { $$ = newComparisonExpr($lhs, $rhs, @$, OP_GE); }

    | AMP expr[op] %prec AMP        { $$ = newUnop($op, @$, OP_ADDR); }

    | STAR expr[op] %prec PLUS      { $$ = newUnop($op, @$, OP_DEREF); }
    
    | PLUS expr[op] %prec PLUS      { $$ = newUnop($op, @$, OP_POS); }
    | MINUS expr[op] %prec MINUS    { $$ = newUnop($op, @$, OP_NEG); }
    | NOT expr[op]                  { $$ = newUnop($op, @$, OP_NOT); }
    | BITNOT expr[op]               { $$ = newUnop($op, @$, OP_BITNOT); }

    | LPAREN expr[op] RPAREN         { $$ = $op; }

    | classInit                { $$ = $classInit; }
    | newExpr
    | list_stmt                  { $$ = $list_stmt; } 
    | index_stmt                 { $$ = $index_stmt; $$->isglobal = $index_stmt->isglobal;}
    | standAloneExpr             { $$ = $standAloneExpr; }
;

standAloneExpr:
      IDENTIFIER INC %prec INC  { $$ = newUnop($IDENTIFIER, @IDENTIFIER, OP_INC); $$->isglobal = $IDENTIFIER->isglobal;}
    | IDENTIFIER DEC %prec INC  { $$ = newUnop($IDENTIFIER, @IDENTIFIER, OP_DEC); $$->isglobal = $IDENTIFIER->isglobal; }
    | delExpr
    | expr DOT IDENTIFIER %prec DOT
    {
      $$ = newMember($expr, $IDENTIFIER->var, @$);
      ast_free($IDENTIFIER);
    }
    | IDENTIFIER[owner] SCOPE IDENTIFIER[id] %prec DOT
    {
      $$ = newStaticMember($owner->var, $id->var, @$);
      ast_free($owner);
      ast_free($id);
    }
    | IDENTIFIER[owner] SCOPE IDENTIFIER[id] LPAREN opt_args RPAREN
    {
      $$ = newStaticMethodCall($owner->var, $id->var, $opt_args, @$);
      ast_free($owner);
      ast_free($id);
    }
    | expr DOT IDENTIFIER LPAREN opt_args RPAREN
    {
      $$ = newMethodCall($expr, $IDENTIFIER->var, $opt_args, @$);
      ast_free($IDENTIFIER);
    }
    | expr ARROW IDENTIFIER {
        $$ = makeDerefMember($expr, $IDENTIFIER->var, 1, @$);
        ast_free($IDENTIFIER);
    }
    | expr DOUBLE_DEREF_ARROW IDENTIFIER {
        $$ = makeDerefMember($expr, $IDENTIFIER->var, 2, @$);
        ast_free($IDENTIFIER);
    }
    | expr TRIPLE_DEREF_ARROW IDENTIFIER {
        $$ = makeDerefMember($expr, $IDENTIFIER->var, 3, @$);
        ast_free($IDENTIFIER);
    }
    | IDENTIFIER LPAREN opt_args RPAREN
      {
          $$ = newFnCall($IDENTIFIER->var, $opt_args, @$);
          ast_free($IDENTIFIER);
      }
    | expr[cond] QUESTION expr[when_true] COLON expr[when_false] %prec QUESTION
                                { $$ = newTernary($cond, $when_true, $when_false, @$); }
;

newExpr:
  NEW allocation_mutability IDENTIFIER LPAREN opt_args RPAREN
    {
      $$ = newNewExpr($IDENTIFIER->var, $opt_args, $allocation_mutability, @$);
      ast_free($IDENTIFIER);
    }
  | NEW allocation_mutability IDENTIFIER LSQUARE expr RSQUARE LPAREN opt_args RPAREN
    {
      $$ = newNewArrayExpr($IDENTIFIER->var, $opt_args, $allocation_mutability, $expr, @$);
      ast_free($IDENTIFIER);
    }
  | NEW allocation_mutability IDENTIFIER STAR LSQUARE expr RSQUARE
    {
      $$ = newNewPointerArrayExpr($IDENTIFIER->var, $expr, @$);
      $$->newExpr.isMutable = $allocation_mutability;
      ast_free($IDENTIFIER);
    }
;

delExpr:
  DEL expr
    {
      $$ = newDelete($expr, false, false, @$);
    }
  | DEL STAR LSQUARE RSQUARE expr
    {
      $$ = newDelete($expr, true, true, @$);
    }
  | DEL LSQUARE AMP RSQUARE expr
    {
      $$ = newDelete($expr, true, true, @$);
      $$->deleteExpr.isStackPtrList = true;
    }
  | DEL LSQUARE RSQUARE expr
    {
      $$ = newDelete($expr, true, false, @$);
    }
;
