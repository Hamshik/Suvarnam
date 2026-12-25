/* Rule fragment included from parser.yy. */
list_stmt:
    LSQUARE args RSQUARE       { $$ = newList($args, @$); }
;

indexing:
    LSQUARE expr RSQUARE
    {
        SA::idxExpr* idx_node = new SA::idxExpr;
        idx_node->exprNode = $expr;
        idx_node->depth = 1;
        idx_node->next = NULL;
        $$ = idx_node;
    }
;

index_stmt:
    expr indexing 
    { 
        $$ = newIdx($expr, $indexing, false, @$);
        $$->isglobal = $expr->isglobal;
    }
;

optLsSize:
    /* empty */                 { $$ = static_cast<size_t>(0); } 
    | NUMBER                    { $$ = (size_t)SA_parse_u128($NUMBER->literal.raw, NULL); }
;