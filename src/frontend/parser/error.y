/* Rule fragment included from parser.yy — tight header recovery only. */

for_error:
      FOR LPAREN error RPAREN exprStmt
      {
          panic(@$, PARSE_SYNTAX,
                "invalid 'for' loop header; expected 'for (let|var <name> in <iterable>)'");
          $$ = nullptr;
          yyerrok;
      }
;

while_error:
      WHILE LPAREN error RPAREN exprStmt
      {
          panic(@$, PARSE_SYNTAX,
                "invalid 'while' loop header; expected 'while (<cond>)' or 'while (<cond> : <assign>)'");
          $$ = nullptr;
          yyerrok;
      }
;

if_error:
      IF LPAREN error RPAREN exprStmt %prec LOWER_THAN_ELSE
      {
          panic(@$, PARSE_SYNTAX,
                "invalid 'if' condition; expected 'if (<expr>)'");
          $$ = nullptr;
          yyerrok;
      }
    | IF LPAREN error RPAREN exprStmt ELSE exprStmt
      {
          panic(@$, PARSE_SYNTAX,
                "invalid 'if' condition; expected 'if (<expr>)'");
          $$ = nullptr;
          yyerrok;
      }
;