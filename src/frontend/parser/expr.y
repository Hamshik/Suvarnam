/* Rule fragment included from parser.yy. */
isMut:
    /* empty */ { $$ = true; }
    | NOT MUT  { $$ = false; }
;

expr:
    NUMBER                      { $$ = $NUMBER; }
    | IDENTIFIER[id]            { $$ = $id; }
    | STRING_LITERAL            { $$ = $STRING_LITERAL; }
    | CHAR_LITERAL              { $$ = $CHAR_LITERAL; }
    | BOOL_LITERAL              { $$ = $BOOL_LITERAL; }
    | NULL_LITERAL              { $$ = $NULL_LITERAL; }

    | expr[lhs] PLUS     expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_ADD); }
    | expr[lhs] MINUS    expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_SUB); }
    | expr[lhs] STAR     expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_MUL); }
    | expr[lhs] SLASH    expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_DIV); }
    | expr[lhs] MOD      expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_MOD); }
    | expr[lhs] POWER    expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_POW); }

    | expr[lhs] LSHIFT   expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_LSHIFT); }
    | expr[lhs] RSHIFT   expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_RSHIFT); }

    | expr[lhs] AMP      expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_BITAND); }
    | expr[lhs] BITXOR   expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_BITXOR); }
    | expr[lhs] PIPE     expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_BITOR); }

    | expr[lhs] AND      expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_AND); }
    | expr[lhs] OR       expr[rhs]     { $$ = newBinop($lhs, $rhs, @$, OP_OR); }

    | expr[lhs] EQ       expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_EQ); }
    | expr[lhs] NEQ      expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_NEQ); }
    | expr[lhs] LT       expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_LT); }
    | expr[lhs] LE       expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_LE); }
    | expr[lhs] GT       expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_GT); }
    | expr[lhs] GE       expr[rhs]     { $$ = newComparisonExpr($lhs, $rhs, @$, OP_GE); }

    | AMP expr[op] %prec AMP        { $$ = newUnop($op, @$, OP_ADDR); }
    | STAR expr[op] %prec PLUS      { $$ = newUnop($op, @$, OP_DEREF); }
    | PLUS expr[op] %prec PLUS      { $$ = newUnop($op, @$, OP_POS); }
    | MINUS expr[op] %prec MINUS    { $$ = newUnop($op, @$, OP_NEG); }
    | NOT expr[op]                  { $$ = newUnop($op, @$, OP_NOT); }
    | BITNOT expr[op]               { $$ = newUnop($op, @$, OP_BITNOT); }

    | LPAREN expr[op] RPAREN         { $$ = $op; }
    | classInit                { $$ = $classInit; }
    | newExpr                   { $$ = $newExpr; }
    | list_stmt                  { $$ = $list_stmt; } 
    | index_stmt                 { $$ = $index_stmt; $$->isglobal = $index_stmt->isglobal;}
    | IDENTIFIER[id] INC %prec INC  { $$ = newUnop($id, @$, OP_INC); $$->isglobal = $id->isglobal;}
    | IDENTIFIER[id] DEC %prec INC  { $$ = newUnop($id, @$, OP_DEC); $$->isglobal = $id->isglobal; }
    | delExpr
    | expr[_expr] DOT IDENTIFIER[id] %prec DOT
    {
      $$ = newMember($_expr, $id->as<std::string>().c_str(), @$);
      ast_free($id);
    }
    | IDENTIFIER[owner] SCOPE IDENTIFIER[id] %prec DOT
    {
      $$ = newStaticMember($owner->as<std::string>().c_str(), $id->as<std::string>().c_str(), @$);
      ast_free($owner);
      ast_free($id);
    }
    | IDENTIFIER[owner] SCOPE IDENTIFIER[id] LPAREN optArgs RPAREN
    {
      $$ = newStaticMethodCall($owner->as<std::string>().c_str(), $id->as<std::string>().c_str(), $optArgs, @$);
      ast_free($owner);
      ast_free($id);
    }
    | expr[_expr] DOT IDENTIFIER[id] LPAREN optArgs RPAREN
    {
      $$ = newMethodCall($_expr, $id->as<std::string>().c_str(), $optArgs, @$);
      ast_free($id);
    }
    | expr[_expr] ARROW IDENTIFIER[id] {
        $$ = makeDerefMember($_expr, $id->as<std::string>().c_str(), 1, @$);
        ast_free($id);
    }
    | expr[_expr] DOUBLE_DEREF_ARROW IDENTIFIER[id] {
        $$ = makeDerefMember($_expr, $id->as<std::string>().c_str(), 2, @$);
        ast_free($id);
    }
    | expr[_expr] TRIPLE_DEREF_ARROW IDENTIFIER[id] {
        $$ = makeDerefMember($_expr, $id->as<std::string>().c_str(), 3, @$);
        ast_free($id);
    }
    | IDENTIFIER[id] LPAREN optArgs RPAREN
      {
          $$ = newFnCall($id->as<std::string>().c_str(), $optArgs, @$);
          ast_free($id);
      }
    | expr[cond] QUESTION expr[then] COLON expr[else] %prec QUESTION
                                { $$ = newTernary($cond, $then, $else, @$); }
;

newExpr:
  NEW isMut IDENTIFIER[id] LPAREN optArgs RPAREN
    {
      $$ = newNewExpr($id->as<std::string>().c_str(), $optArgs, $isMut, @$);
      ast_free($id);
    }
  | NEW isMut IDENTIFIER[id] LSQUARE expr RSQUARE LPAREN optArgs RPAREN
    {
      $$ = newNewArrayExpr($id->as<std::string>().c_str(), $optArgs, $isMut, $expr, @$);
      ast_free($id);
    }
  | NEW isMut IDENTIFIER[id] STAR LSQUARE expr RSQUARE
    {
      $$ = newNewPointerArrayExpr($id->as<std::string>().c_str(), $expr, @$);
      $$->as<ASTNewExpr>().isMutable = $isMut;
      ast_free($id);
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
      $$->as<ASTDeleteExpr>().isStackPtrList = true;
    }
  | DEL LSQUARE RSQUARE expr
    {
      $$ = newDelete($expr, true, false, @$);
    }
;