#include "shared/nodes.h"

ASTNode* newRange(ASTNode* start, ASTNode* end, ASTNode* step, bool isexslusive) {
    ASTNode* node = new ASTNode();
    node->kind = AST_RANGE;
    node->range.start = start;
    node->range.end = end;
    node->range.step = step; // Will be NULL if no step is provided
    node->type = new SA::Type(RANGE, NULL); // Initial type, semantic analysis will confirm
    node->range.isexslusive = isexslusive;
    return node;
}

ASTNode* newBreak(SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_BREAK;
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode* newCont(SA::Location loc){
    ASTNode* node = new ASTNode;
    node->kind = AST_CONTINUE;
    node->type = NULL;
    node->loc = loc;
    return node;
}


ASTNode* newFor(const char* var, ASTNode *interable, ASTNode *body, SA::Location loc, bool ismut) {
    ASTNode *node = new ASTNode;
    node->kind = AST_FOR;
    node->fornode.iterable = interable;
    node->fornode.body = body;
    node->fornode.iterator_var_name = strdup(var);
    node->type = NULL;
    node->fornode.isVarMut = ismut;
    node->loc = loc;
    return node;
}

ASTNode* newWhile(ASTNode *cond, ASTNode *body, ASTNode* expr, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_WHILE;
    node->whilenode.cond = cond;
    node->whilenode.body = body;
    node->whilenode.expr = expr;
    node->type = NULL;
    node->loc = loc;
    return node;
}