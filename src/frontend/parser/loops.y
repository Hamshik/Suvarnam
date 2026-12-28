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
    IDENTIFIER[id]                           { $$ = $id; } %prec FOR_ITERABLE_END
    | list_stmt
    | range
    | IDENTIFIER[id] LPAREN optArgs RPAREN
    {
        $$ = newFnCall($id->as<std::string>().c_str(), $optArgs, @$);
        ast_free($id);
    }
    | LPAREN expr RPAREN                { $$ = $expr; }
;

for_stmt:
    FOR LPAREN LET IDENTIFIER[id] IN for_iterable RPAREN exprStmt
    {
        $$ = newFor($id->as<std::string>().c_str(), $for_iterable, $exprStmt, @$, false);
        ast_free($id);
    }
    | FOR LPAREN VAR IDENTIFIER[id] IN for_iterable RPAREN exprStmt
    {
        $$ = newFor($id->as<std::string>().c_str(), $for_iterable, $exprStmt, @$, true);
        ast_free($id);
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
