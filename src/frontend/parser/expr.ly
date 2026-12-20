expr:
    NUMBER                      { $$ = $1; }
    | IDENTIFIER                { $$ = $1; }
    | STRING_LITERAL            { $$ = $1; }
    | CHAR_LITERAL              { $$ = $1; }
    | BOOL_LITERAL              { $$ = $1; }
    | NULL_LITERAL              { $$ = $1; }

    | expr PLUS expr            { $$ = newBinop($1, $3, @1 + @3, OP_ADD); }
    | expr MINUS expr           { $$ = newBinop($1, $3, @1 + @3, OP_SUB); }
    | expr STAR expr            { $$ = newBinop($1, $3, @1 + @3, OP_MUL); }
    | expr SLASH expr           { $$ = newBinop($1, $3, @1 + @3, OP_DIV); }
    | expr MOD expr             { $$ = newBinop($1, $3, @1 + @3, OP_MOD); }
    | expr POWER expr           { $$ = newBinop($1, $3, @1 + @3, OP_POW); }

    | expr LSHIFT expr          { $$ = newBinop($1, $3, @1 + @3, OP_LSHIFT); }
    | expr RSHIFT expr          { $$ = newBinop($1, $3, @1 + @3, OP_RSHIFT); }

    | expr AMP expr             { $$ = newBinop($1, $3, @1 + @3, OP_BITAND); }
    | expr BITXOR expr          { $$ = newBinop($1, $3, @1 + @3, OP_BITXOR); }
    | expr PIPE expr            { $$ = newBinop($1, $3, @1 + @3, OP_BITOR); }

    | expr AND expr             { $$ = newBinop($1, $3, @1 + @3, OP_AND); }
    | expr OR expr              { $$ = newBinop($1, $3, @1 + @3, OP_OR); }

    | expr EQ expr              { $$ = newComparisonExpr($1, $3, @1 + @3, OP_EQ); }
    | expr NEQ expr             { $$ = newComparisonExpr($1, $3, @1 + @3, OP_NEQ); }
    | expr LT expr              { $$ = newComparisonExpr($1, $3, @1 + @3, OP_LT); }
    | expr LE expr              { $$ = newComparisonExpr($1, $3, @1 + @3, OP_LE); }
    | expr GT expr              { $$ = newComparisonExpr($1, $3, @1 + @3, OP_GT); }
    | expr GE expr              { $$ = newComparisonExpr($1, $3, @1 + @3, OP_GE); }

    | AMP expr %prec AMP        { $$ = newUnop($2, @1 + @2, OP_ADDR); }

    | STAR expr %prec PLUS      { $$ = newUnop($2, @1 + @2, OP_DEREF); }
    
    | PLUS expr %prec PLUS      { $$ = newUnop($2, @1 + @2, OP_POS); }
    | MINUS expr %prec MINUS    { $$ = newUnop($2, @1 + @2, OP_NEG); }
    | NOT expr                  { $$ = newUnop($2, @1 + @2, OP_NOT); }
    | BITNOT expr               { $$ = newUnop($2, @1 + @2, OP_BITNOT); }

    | LPAREN expr RPAREN         { $$ = $2; }

    | classInit                { $$ = $1; }
    | NEW IDENTIFIER LPAREN opt_args RPAREN
      {
        $$ = newNewExpr($2->var, $4, false, @1 + @5);
        ast_free($2);
      }
    | NEW IDENTIFIER LSQUARE expr RSQUARE LPAREN opt_args RPAREN
      {
        $$ = newNewArrayExpr($2->var, $7, false, $4, @1 + @8);
        ast_free($2);
      }
    | NEW IDENTIFIER STAR LSQUARE expr RSQUARE
      {
        $$ = newNewPointerArrayExpr($2->var, $5, @1 + @6);
        ast_free($2);
      }
    | NEW MUT IDENTIFIER LSQUARE expr RSQUARE LPAREN opt_args RPAREN
      {
        $$ = newNewArrayExpr($3->var, $8, true, $5, @1 + @9);
        ast_free($3);
      }
    | NEW MUT IDENTIFIER LPAREN opt_args RPAREN
      {
        $$ = newNewExpr($3->var, $5, true, @1 + @6);
        ast_free($3);
      }
    | NEW IDENTIFIER LBRACE classInitFields RBRACE
      {
        $$ = newNewAggregate($2->var, $4, false, @1 + @5);
        ast_free($2);
      }
    | NEW MUT IDENTIFIER LBRACE classInitFields RBRACE
      {
        $$ = newNewAggregate($3->var, $5, true, @1 + @6);
        ast_free($3);
      }
    | list_stmt                  { $$ = $1; } 
    | index_stmt                 { $$ = $1; $$->isglobal = $1->isglobal;}
    | standAloneExpr             { $$ = $1; }
;

standAloneExpr:
      IDENTIFIER INC %prec INC  { $$ = newUnop($1, @1, OP_INC); $$->isglobal = $1->isglobal;}
    | IDENTIFIER DEC %prec INC  { $$ = newUnop($1, @1, OP_DEC); $$->isglobal = $1->isglobal; }
    | DEL expr
      {
        $$ = newDelete($2, false, false, @1 + @2);
      }
    | DEL STAR LSQUARE RSQUARE expr
      {
        $$ = newDelete($5, true, true, @1 + @5);
      }
    | DEL LSQUARE AMP RSQUARE expr
      {
        $$ = newDelete($5, true, true, @1 + @5);
        $$->deleteExpr.isStackPtrList = true;
      }
    | DEL LSQUARE AMP ELLIPSIS RSQUARE expr
      {
        $$ = newDelete($6, true, true, @1 + @6);
        $$->deleteExpr.isStackPtrList = true;
      }
    | DEL LSQUARE RSQUARE expr
      {
        $$ = newDelete($4, true, false, @1 + @4);
      }
    | expr DOT IDENTIFIER %prec DOT
    {
      $$ = newMember($1, $3->var, @1 + @3);
      ast_free($3);
    }
    | IDENTIFIER SCOPE IDENTIFIER
    {
      $$ = newStaticMember($1->var, $3->var, @1 + @3);
      ast_free($1);
      ast_free($3);
    }
    | IDENTIFIER SCOPE IDENTIFIER LPAREN opt_args RPAREN
    {
      $$ = newStaticMethodCall($1->var, $3->var, $5, @1 + @6);
      ast_free($1);
      ast_free($3);
    }
    | expr DOT IDENTIFIER LPAREN opt_args RPAREN
    {
      $$ = newMethodCall($1, $3->var, $5, @1 + @6);
      ast_free($3);
    }
    | expr ARROW IDENTIFIER {
        $$ = makeDerefMember($1, $3->var, 1, @1 + @3);
        ast_free($3);
    }
    | expr DOUBLE_DEREF_ARROW IDENTIFIER {
        $$ = makeDerefMember($1, $3->var, 2, @1 + @3);
        ast_free($3);
    }
    | expr TRIPLE_DEREF_ARROW IDENTIFIER {
        $$ = makeDerefMember($1, $3->var, 3, @1 + @3);
        ast_free($3);
    }
    | IDENTIFIER LPAREN opt_args RPAREN
      {
          $$ = newFnCall($1->var, $3, @1 + @4);
          ast_free($1);
      }
    | expr QUESTION expr COLON expr %prec QUESTION
                                { $$ = newTernary($1, $3, $5, @1 + @5); }
;
