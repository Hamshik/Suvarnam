/* Rule fragment included from parser.yy. */

structs:
    CLASS IDENTIFIER[id] LBRACE classMembers RBRACE
    {
        $$ = newClass($id->as<std::string>().c_str(), $classMembers, @$);
        ast_free($id);
    }
;

classMembers:
    /* empty */ { $$ = nullptr; }
    | classMembers[members] classMember
      {
          $$ = $members ? $members : new std::vector<ASTNode*>();
          if ($classMember) $$->push_back($classMember);
      }
;

classMember:
    field { $$ = $field; }
    | fnDef { $$ = $fnDef; }
    | classCtorPrefix optIdent LPAREN optParams RPAREN fnBlock
      {
          $$ = newFn("init", $optParams.params, $optParams.count,
                     SA::currentArena().make<SA::Type>(VOID, nullptr), $fnBlock, @$);
          setFnModifiers($$, $classCtorPrefix.isStatic, $classCtorPrefix.access, $classCtorPrefix.hasAccess);
          markClassMethod($$, $optIdent ? $optIdent->as<std::string>().c_str() : nullptr);
          ast_free($optIdent);
      }
    | classDtorPrefix optIdent LPAREN RPAREN fnBlock
      {
          $$ = newFn("del", nullptr, 0, SA::currentArena().make<SA::Type>(VOID, nullptr),
                     $fnBlock, @$);
          setFnModifiers($$, $classDtorPrefix.isStatic, $classDtorPrefix.access, $classDtorPrefix.hasAccess);
          markClassMethod($$, $optIdent ? $optIdent->as<std::string>().c_str() : nullptr);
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
    IDENTIFIER[id] LBRACE classInitFields RBRACE
    {
        $$ = newClassInit($id->as<std::string>().c_str(), $classInitFields, @$);
        ast_free($id);
    }
;

classInitFields:
    /* empty */                         { $$ = nullptr; }
    | classInitField                    { $$ = new std::vector<ASTNode*>{$classInitField}; }
    | classInitFields[fields_so_far] COMMA classInitField
                                        { $$ = $fields_so_far; $$->push_back($classInitField); }
    | classInitFields[fields_so_far] COMMA         { $$ = $fields_so_far; }
;

classInitField:
    IDENTIFIER[id] COLON expr
    {
        $$ = newField(nullptr, $expr, $id->as<std::string>(), @$);
        ast_free($id);
    }
    | expr                              { $$ = $expr; }
;

field:
    optModifiers LET types IDENTIFIER[id] optFieldVal SEMICOLON
    {
        $$ = newField($types, $optFieldVal, $id->as<std::string>(), @$);
        auto &f = $$->as<ASTField>();
        f.isStatic = $optModifiers.isStatic;
        f.access = $optModifiers.access;
        f.hasExplicitAccess = $optModifiers.hasAccess;
        ast_free($id);
    }
    | optModifiers LET IDENTIFIER[id] ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $expr, $id->as<std::string>(), @$);
        auto &f = $$->as<ASTField>();
        f.isStatic = $optModifiers.isStatic;
        f.access = $optModifiers.access;
        f.hasExplicitAccess = $optModifiers.hasAccess;
        ast_free($id);
    }
    | optModifiers MUT types IDENTIFIER[id] optFieldVal SEMICOLON
    {
        $$ = newField($types, $optFieldVal, $id->as<std::string>(), @$);
        auto &f = $$->as<ASTField>();
        f.isStatic = $optModifiers.isStatic;
        f.access = $optModifiers.access;
        f.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($id);
    }
    | optModifiers MUT IDENTIFIER[id] SEMICOLON
    {
        $$ = newField(nullptr, nullptr, $id->as<std::string>(), @$);
        auto &f = $$->as<ASTField>();
        f.isStatic = $optModifiers.isStatic;
        f.access = $optModifiers.access;
        f.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($id);
    }
    | optModifiers MUT IDENTIFIER[id] ASSIGN expr SEMICOLON
    {
        $$ = newField(nullptr, $expr, $id->as<std::string>(), @$);
        auto &f = $$->as<ASTField>();
        f.isStatic = $optModifiers.isStatic;
        f.access = $optModifiers.access;
        f.hasExplicitAccess = $optModifiers.hasAccess;
        $$->ismut = true;
        ast_free($id);
    }
;

optModifiers:
    /* empty */ { $$ = SA::Modifiers{}; }
    | modifiers { $$ = $modifiers; }
;

optFieldVal:
    /* empty */                         { $$ = nullptr; }
    | ASSIGN expr                       { $$ = $expr; }
;

optIdent:
    /* empty */ { $$ = nullptr; }
    | IDENTIFIER[id] { $$ = $id; }
;

enums:
    ENUM IDENTIFIER[id] LBRACE enumIdents RBRACE    { $$ = newEnum($id, $enumIdents, @$); }
    | ENUM CLASS IDENTIFIER[id] LBRACE enumClassIdents SEMICOLON classMembers RBRACE 
        { $$ = newEnum($id, $enumClassIdents, @$, true, $classMembers); }
;

enumIdent:
    IDENTIFIER[id] optFieldVal { $$ = newEnumIdent($id, $optFieldVal, @$); }
;

enumIdents:
    enumIdent                     { $$ = new std::vector<ASTNode*>{$enumIdent}; }
    | enumIdents[eIdents] COMMA enumIdent  { $$ = $eIdents; $$->push_back($enumIdent); }
;

enumClassIdent:
    IDENTIFIER[id] LPAREN args RPAREN { $$ = newEnumClassIdent($id, $args, @$); }
    | IDENTIFIER[id]                  { $$ = newEnumClassIdent($id, nullptr, @id); }
;

enumClassIdents:
    enumClassIdent                     { $$ = new std::vector<ASTNode*>{$enumClassIdent}; }
    | enumClassIdents[evarients] COMMA enumClassIdent  { $$ = $evarients; $$->push_back($enumClassIdent); }
;
