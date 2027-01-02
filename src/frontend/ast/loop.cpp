#include "shared/nodes.h"

ASTNode* newRange(ASTNode* start, ASTNode* end, ASTNode* step, bool isexslusive) {
    ASTNode* node = makeASTNode(AST_RANGE);
    auto &range = node->as<ASTRange>();
    range.start = start;
    range.end = end;
    range.step = step; // Will be NULL if no step is provided
    node->type = SA::currentArena().make<SA::Type>(RANGE, nullptr); // Initial type, semantic analysis will confirm
    range.isexslusive = isexslusive;
    return node;
}

ASTNode* newBreak(SA::Location loc) {
    ASTNode *node = makeASTNode(AST_BREAK);
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode* newCont(SA::Location loc){
    ASTNode* node = makeASTNode(AST_CONTINUE);
    node->type = NULL;
    node->loc = loc;
    return node;
}


ASTNode* newFor(const char* var, ASTNode *interable, ASTNode *body, SA::Location loc, bool ismut) {
    ASTNode *node = makeASTNode(AST_FOR);
    auto &fornode = node->as<ASTFor>();
    fornode.iterable = interable;
    fornode.body = body;
    fornode.iterator_var_name = var ? var : "";
    node->type = NULL;
    fornode.isVarMut = ismut;
    node->loc = loc;
    return node;
}

ASTNode* newWhile(ASTNode *cond, ASTNode *body, ASTNode* expr, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_WHILE);
    auto &whilenode = node->as<ASTWhile>();
    whilenode.cond = cond;
    whilenode.body = body;
    whilenode.expr = expr;
    node->type = NULL;
    node->loc = loc;
    return node;
}