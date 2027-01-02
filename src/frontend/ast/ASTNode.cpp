#include "shared/enums.h"
#include "shared/structs.h"
#include "ast/ast.h"
#include <stdio.h>
#include <string.h>



ASTNode* newNum(const char *rawval, DataTypes datatype, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_NUM);
    node->type = SA::currentArena().make<SA::Type>(datatype, nullptr);
    if (node->type) node->type->size = 0; // Initialize to prevent garbage values
    node->loc = loc;
    auto &lit = node->as<ASTLiteral>();
    lit.raw = rawval ? rawval : "";
    lit.len = lit.raw.size();
    return node;
}

ASTNode *newStr(char *rawval, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_STR);
    node->type = SA::currentArena().make<SA::Type>(STRINGS, nullptr);
    auto &lit = node->as<ASTLiteral>();
    lit.raw = rawval ? rawval : "";
    lit.len = lit.raw.size();
    if (node->type) node->type->size = lit.len;
    node->loc = loc;
    return node;
}

ASTNode *newChar(const char *bytes, size_t len, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_CHAR);
    node->type = SA::currentArena().make<SA::Type>(CHARACTER, nullptr);
    node->loc = loc;
    auto &lit = node->as<ASTLiteral>();
    lit.len = len;
    if (bytes)
        lit.raw.assign(bytes, len);
    return node;
}

ASTNode* newBool(bool val, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_BOOL);
    node->type = SA::currentArena().make<SA::Type>(BOOL, nullptr);
    if (node->type) node->type->size = 1;
    node->loc = loc;
    auto &lit = node->as<ASTLiteral>();
    lit.raw = val ? "true" : "false";
    lit.len = lit.raw.size();
    return node;
}

ASTNode *newNull(SA::Location loc) {
    ASTNode *node = makeASTNode(AST_NULL);
    node->type = SA::currentArena().make<SA::Type>(PTR, nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newTernary(ASTNode *cond, ASTNode *thenExpr, ASTNode *elseExpr,
                    SA::Location loc) {
    ASTNode *node = makeASTNode(AST_TERNARY);
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
    auto &ternary = node->as<ASTTernary>();
    ternary.cond = cond;
    ternary.thenExpr = thenExpr;
    ternary.elseExpr = elseExpr;
    node->loc = loc;
    return node;
}

ASTNode* newVar(const char *name, DataTypes datatype, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_VAR);
    node->isglobal = name && name[0] == '@';
    node->as<std::string>() = name ? (node->isglobal ? name + 1 : name) : "";
    node->type = SA::currentArena().make<SA::Type>(datatype, nullptr);
    if (node->type) node->type->size = 0;
    node->loc = loc;
    return node;
}

ASTNode* newUnop(ASTNode *operand, SA::Location loc, OP_kind_t op) {
    ASTNode *node = makeASTNode(AST_UNOP);
    auto &unop = node->as<ASTUnop>();
    unop.op = op;
    // Unary ops usually inherit the type of the operand
    node->type = SA::currentArena().make<SA::Type>(operand->type->base, operand->type->inner);
    if (node->type) node->type->size = operand->type->size;
    unop.operand = operand;
    node->loc = loc;
    return node;
}

ASTNode* newBinop(ASTNode *left, ASTNode *right, SA::Location loc, OP_kind_t op) {
    ASTNode *node = makeASTNode(AST_BINOP);
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr); // Resolved during semantic analysis
    if (node->type) node->type->size = 0;
    auto &bin = node->as<ASTBinop>();
    bin.op = op;
    bin.left = left;
    bin.right = right;
    node->loc = loc;
    return node;
}

ASTNode *cloneComparisonOperand(const ASTNode *source);
ASTNode *rightmostComparison(ASTNode *node);

ASTNode *newComparisonExpr(ASTNode *left, ASTNode *right, SA::Location loc,
                           OP_kind_t op) {
    if (!left || !right)
        return nullptr;
    if (left->isComparisonChain) {
        ASTNode *previous = rightmostComparison(left);
        ASTNode *middle = previous && previous->kind == AST_BINOP
                              ? cloneComparisonOperand(previous->as<ASTBinop>().right)
                              : nullptr;
        if (middle) {
            ASTNode *nextComparison = newBinop(middle, right, loc, op);
            nextComparison->isComparisonChain = true;
            ASTNode *chain = newBinop(left, nextComparison, loc, OP_AND);
            chain->isComparisonChain = true;
            return chain;
        }
    }
    ASTNode *comparison = newBinop(left, right, loc, op);
    comparison->isComparisonChain = true;
    return comparison;
}

ASTNode* newAssign(ASTNode *lhs, ASTNode *rhs, SA::Type* datatype, bool is_mutable, SA::Location loc, OP_kind_t op) {
    ASTNode *node = makeASTNode(AST_ASSIGN);
    auto &assign = node->as<ASTAssign>();
    assign.op = op;
    assign.lhs = lhs;
    assign.rhs = rhs;
    assign.isDec = false;
    node->type = datatype; // Already heap-allocated by the parser
    node->isDynamic = false;
    node->ismut = is_mutable;
    node->loc = loc;
    return node;
}

ASTNode* newBlock(std::vector<ASTNode*> *stmts, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_BLOCK);
    if (stmts) {
        node->as<ASTBlock>().stmts = std::move(*stmts);
        delete stmts;
    }
    node->type = NULL; // Explicitly NULL as BLOCK represents a block/flow, not a value
    node->loc = loc;
    return node;
}

ASTNode* newIf(ASTNode *cond, ASTNode *thenB, ASTNode *elseB, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_IF);
    auto &ifnode = node->as<ASTIf>();
    ifnode.cond = cond;
    ifnode.thenBranch = thenB;
    ifnode.elseBranch = elseB;
    node->type = NULL;
    node->loc = loc;
    return node;
}


ASTNode* newList(std::vector<ASTNode*> *elements, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_LIST);
    auto &list = node->as<ASTList>();
    if (elements) {
        list.elements = std::move(*elements);
        delete elements;
    }
    list.count = list.elements.size();
    node->type = SA::currentArena().make<SA::Type>(LIST, nullptr); // Base list type
    if (node->type) node->type->size = 0;
    node->loc = loc;
    return node;
}

ASTNode* newIdx(ASTNode *target, SA::idxExpr *index, bool islhs , SA::Location loc) {
    ASTNode *node = makeASTNode(AST_INDEX);
    auto &idx = node->as<ASTIndex>();
    idx.target = target;
    idx.idx = index;
    idx.islhs = islhs;
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr); // Sub-type resolved during semantic analysis
    node->loc = loc;
    return node;
}

ASTNode* newImport(const char *path, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_IMPORT);
    node->as<std::string>() = path ? path : "";
    node->type = NULL;
    node->loc = loc;
    return node;
}
