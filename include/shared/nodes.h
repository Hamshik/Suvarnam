#pragma once
#include "structs.h"

typedef struct ASTNode {
    ASTKind kind;

    SA::Type* type;
    bool isglobal = false;
    bool is_variadic = false;
    bool isDynamic = false;
    bool isComparisonChain = false;
    
    bool ismut;
    SA::Location loc; /* 0-based byte offset (start) */ /* 0-based byte offset (end) */ 

    union {
        // variables
        char *var;
        // literals
        struct {
            char *raw;     // e.g. "123", "3.14", "true", "hello"
            size_t len;
        } literal;
        // binary operations
        struct {
            OP_kind_t op;
            struct ASTNode *left, *right;
        } bin;
        // unary operations
        struct {
            OP_kind_t op;
            struct ASTNode *operand;
        } unop;
        // assignment
        struct {
            struct ASTNode *lhs, *rhs;
            bool isDec;
            OP_kind_t op;
        } assign;
        // sequence of statements
        struct { struct ASTNode *a, *b; } seq;
        // conditionals
        struct { struct ASTNode *cond, *thenBranch, *elseBranch; } ifnode;
        struct { struct ASTNode *cond, *thenExpr, *elseExpr; } ternary;
        //loops
        struct { struct ASTNode *cond, *body, *expr; } whilenode;
        // New: Python-like for-in loop
        struct {
            char *iterator_var_name; // The name of the loop variable (e.g., 'i' in 'for i in range')
            struct ASTNode *iterable; // The expression representing the iterable (e.g., an AST_RANGE node)
            struct ASTNode *body;     // The loop body
            bool isVarMut;
        } fornode;
        
        // function definition and call
        struct { char *name; char *owner; char *symbolName; char *declaredClassName; SA::Param *params; int paramCount; struct ASTNode *body; bool isStatic; AccessLevel access; bool hasExplicitAccess; } fn_def;
        struct { char *name; char *resolvedName; char *staticOwner; struct ASTNode *args; struct ASTNode *receiver; } call;
        struct { struct ASTNode *value; } ret;
        //Import Nodes
        struct { char *path; } importNode;
        // List Nodes
        struct { struct ASTNode *elements; size_t count; } list;
        // Range Nodes
        struct {
            struct ASTNode *start, *end, *step;
            bool isexslusive;
        } range;
        struct { struct ASTNode* block; } block;
        // Index Nodes
        struct {
            struct ASTNode* target; // The thing being indexed (e.g., the variable 'list')
            SA::idxExpr* idx;      // The position (e.g., the number '0' or expr 'i+1')
            bool islhs;
        } index;
        struct { struct ASTNode *defaultField; std::string* name; bool isStatic; AccessLevel access; bool hasExplicitAccess; } field;
        struct { char *name; struct ASTNode *fields; struct ASTNode *methods; struct ASTNode *staticFields; } classDecl;
        struct { char *name; struct ASTNode *fields; } classInit;
        struct {
            char *className;
            struct ASTNode *args;
            struct ASTNode *fields;
            struct ASTNode *arraySize;
            bool isMutable;
            bool isAggregate;
            bool isArray;
            bool isPointerArray;
        } newExpr;
        struct {
            struct ASTNode *operand;
            bool isArray;
            bool isPointerArray;
            bool isStackPtrList;
        } deleteExpr;
        struct {
            struct ASTNode *target;
            std::string *name;
            size_t index;
            bool is_mutable;
            bool is_static;
        } member;
        struct { char *className; std::string *name; bool is_mutable; } staticMember;
        struct { AccessLevel access; } accessLabel;
    };
} ASTNode;
