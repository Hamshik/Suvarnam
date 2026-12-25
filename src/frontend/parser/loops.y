/* Rule fragment included from parser.yy. */
range:
      expr[start] DOT_DOT expr[end] 
        { $$ = newRange($start, $end, NULL, false); }
    | expr[start] DOT_DOT expr[end] DOT_DOT expr[step] 
        { $$ = newRange($start, $end, $step, false); }
    | expr[start] DOT_DOT ASSIGN expr[end] 
        { $$ = newRange($start, $end, NULL, 1); }
    | expr[start] DOT_DOT ASSIGN expr[end] DOT_DOT expr[step] 
        { $$ = newRange($start, $end, $step, 1); }
;

for_iterable:
    IDENTIFIER                           { $$ = $IDENTIFIER; } %prec FOR_ITERABLE_END
    | list_stmt
    | range
    | IDENTIFIER LPAREN opt_args RPAREN
    {
        $$ = newFnCall($IDENTIFIER->var, $opt_args, @$);
        ast_free($IDENTIFIER);
    }
    | LPAREN expr RPAREN                { $$ = $expr; }
;

for_stmt:
    FOR LPAREN LET IDENTIFIER IN for_iterable RPAREN exprStmt
    {
        $$ = newFor($IDENTIFIER->var, $for_iterable, $exprStmt, @$, false);
        ast_free($IDENTIFIER);
    }
    | FOR LPAREN MUT IDENTIFIER IN for_iterable RPAREN exprStmt
    {
        $$ = newFor($IDENTIFIER->var, $for_iterable, $exprStmt, @$, true);
        ast_free($IDENTIFIER);
    }
;

whileAssign:
    assign_expr
;

while_stmt:
    WHILE LPAREN expr RPAREN exprStmt
        { $$ = newWhile($expr, $exprStmt, NULL, @$); }
    | WHILE LPAREN expr COLON whileAssign RPAREN exprStmt
    {
        $$ = newWhile($expr, $exprStmt, $whileAssign, @$);
    }
;
