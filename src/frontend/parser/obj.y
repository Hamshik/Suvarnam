/* Rule fragment included from parser.yy. */

structs:
    CLASS IDENTIFIER LBRACE classMembers RBRACE
    {
        $$ = newClass($IDENTIFIER->var, $classMembers, @$);
        ast_free($IDENTIFIER);
    }
;

classMembers:
    /* empty */ { $$ = null(ASTNode*); }
    | classMember classMembers[remaining_members]
      { $$ = $remaining_members ? newSeq($classMember, $remaining_members) : $classMember; }
;

classMember:
    field { $$ = $field; }
    | fnDef { $$ = $fnDef; }
    | classCtorPrefix optIdent LPAREN optParams RPAREN fnBlock
      {
          $$ = newFn("init", $optParams.params, $optParams.count,
                     new SA::Type(VOID, nullptr), $fnBlock, @$);
          setFnModifiers($$, $classCtorPrefix.isStatic, $classCtorPrefix.access, $classCtorPrefix.hasAccess);
          markClassMethod($$, $optIdent ? $optIdent->var : nullptr);
          ast_free($optIdent);
      }
    | classDtorPrefix optIdent LPAREN RPAREN fnBlock
      {
          $$ = newFn("del", nullptr, 0, new SA::Type(VOID, nullptr),
                     $fnBlock, @$);
          setFnModifiers($$, $classDtorPrefix.isStatic, $classDtorPrefix.access, $classDtorPrefix.hasAccess);
          markClassMethod($$, $optIdent ? $optIdent->var : nullptr);
          ast_free($optIdent);
      }
    | PUBLIC COLON { $$ = newAccessLabel(ACCESS_PUBLIC, @$); }
    | PRIVATE COLON { $$ = newAccessLabel(ACCESS_PRIVATE, @$); }
    | PROTECTED COLON { $$ = newAccessLabel(ACCESS_PROTECTED, @$); }
;

classCtorPrefix:
    fnPrefix NEW
    {
        if ($fnPrefix.isStatic)
            panic(@$, PARSE_SYNTAX,
                  "A constructor cannot be static");
        $$ = $fnPrefix;
        $$.isStatic = false;
    }
    | fnPrefix NEW modifiers
    {
        if ($fnPrefix.isStatic || $modifiers.isStatic)
            panic(@$, PARSE_SYNTAX,
                  "A constructor cannot be static");
        if ($fnPrefix.hasAccess && $modifiers.hasAccess)
            panic(@$, PARSE_SYNTAX,
                  "A constructor can only have one access modifier");
        $$ = $fnPrefix;
        if ($modifiers.hasAccess) {
            $$.access = $modifiers.access;
            $$.hasAccess = true;
        }
        $$.isStatic = false;
    }
;

classDtorPrefix:
    fnPrefix DEL
    {
        if ($fnPrefix.isStatic)
            panic(@$, PARSE_SYNTAX,
                  "A destructor cannot be static");
        $$ = $fnPrefix;
        $$.isStatic = false;
    }
    | fnPrefix DEL modifiers
    {
        if ($fnPrefix.isStatic || $modifiers.isStatic)
            panic(@$, PARSE_SYNTAX,
                  "A destructor cannot be static");
        if ($fnPrefix.hasAccess && $modifiers.hasAccess)
            panic(@$, PARSE_SYNTAX,
                  "A destructor can only have one access modifier");
        $$ = $fnPrefix;
        if ($modifiers.hasAccess) {
            $$.access = $modifiers.access;
            $$.hasAccess = true;
        }
        $$.isStatic = false;
    }
;

classInit:
    IDENTIFIER LBRACE classInitFields RBRACE
    {
        $$ = newClassInit($IDENTIFIER->var, $classInitFields, @$);
        ast_free($IDENTIFIER);
    }
;

classInitFields:
    /* empty */                         { $$ = null(ASTNode*); }
    | classInitField                { $$ = $classInitField; }
    | classInitFields[fields_so_far] COMMA classInitField
                                        { $$ = newSeq($fields_so_far, $classInitField); }
    | classInitFields[fields_so_far] COMMA         { $$ = $fields_so_far; }
;

classInitField:
    IDENTIFIER COLON expr
    {
        $$ = newField(nullptr, $expr, $IDENTIFIER->var, @$);
        ast_free($IDENTIFIER);
    }
    | expr                              { $$ = $expr; }
;

field:
    optModifiers LET types IDENTIFIER optFieldVal SEMICOLON
    {
        $$ = newField($types, $optFieldVal, $IDENTIFIER->var, @$);
        $$->field.isStatic = $optModifiers.isStatic;
        $$->field.access = $optModifiers.access;
        $$->field.hasExplicitAccess = $optModifiers.hasAccess;
        ast_free($IDENTIFIER);
    }
    | optModifiers LET IDENTIFIER ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $expr, $IDENTIFIER->var, @$);
        $$->field.isStatic = $optModifiers.isStatic;
        $$->field.access = $optModifiers.access;
        $$->field.hasExplicitAccess = $optModifiers.hasAccess;
        ast_free($IDENTIFIER);
    }
    | optModifiers MUT types IDENTIFIER optFieldVal SEMICOLON
    {
        $$ = newField($types, $optFieldVal, $IDENTIFIER->var, @$);
        $$->field.isStatic = $optModifiers.isStatic;
        $$->field.access = $optModifiers.access;
        $$->field.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($IDENTIFIER);
    }
    | optModifiers MUT IDENTIFIER SEMICOLON
    {
        $$ = newField(nullptr, nullptr, $IDENTIFIER->var, @$);
        $$->field.isStatic = $optModifiers.isStatic;
        $$->field.access = $optModifiers.access;
        $$->field.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($IDENTIFIER);
    }
    | optModifiers MUT IDENTIFIER ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $expr, $IDENTIFIER->var, @$);
        $$->field.isStatic = $optModifiers.isStatic;
        $$->field.access = $optModifiers.access;
        $$->field.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($IDENTIFIER);
    }
;

optModifiers:
    /* empty */ { $$ = SA::Modifiers{}; }
    | modifiers { $$ = $modifiers; }
;

optFieldVal:
    /* empty */                         { $$ = null(ASTNode*); }
    | ASSIGN expr                       { $$ = $expr; }
;

optIdent:
    /* empty */ { $$ = null(ASTNode *); }
    | IDENTIFIER { $$ = $IDENTIFIER; }
;

enums:
    ENUM IDENTIFIER LBRACE enumIdents RBRACE    { $$ = newEnum($IDENTIFIER, $enumIdents, @$); }
    | ENUM CLASS IDENTIFIER LBRACE enumClassIdents SEMICOLON classMembers RBRACE 
        { $$ = newEnum($IDENTIFIER, $enumClassIdents, @$, true, $classMembers); }
;

enumIdent:
    IDENTIFIER optFieldVal { $$ = newEnumIdent($IDENTIFIER, $optFieldVal, @$); }
;

enumIdents:
    enumIdent                     { $$ = $enumIdent; }
    | enumIdents[eIdents] COMMA enumIdent  { $$ = newSeq($eIdents, $enumIdent); }
;

enumClassIdent:
    IDENTIFIER LPAREN args RPAREN { $$ = newEnumClassIdent($IDENTIFIER, $args, @$); }
    | IDENTIFIER                  { $$ = newEnumClassIdent($IDENTIFIER, nullptr, @IDENTIFIER); }
;

enumClassIdents:
    enumClassIdent                     { $$ = $enumClassIdent; }
    | enumClassIdents[evarients] COMMA enumClassIdent  { $$ = newSeq($evarients, $enumClassIdent); }
;