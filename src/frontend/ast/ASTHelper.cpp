#include "shared/enums.h"
#include "shared/structs.h"
#include <stdlib.h>

void ast_free(ASTNode *n) {
    if (!n) return;

    switch (n->kind) {
        case AST_VAR:
            free(n->var);
            break;

        case AST_NUM:
            free(n->literal.raw);   // free raw literal for ALL literals
            break;

        case AST_STR:
            free(n->literal.raw);
            break;

        case AST_BINOP:
            ast_free(n->bin.left);
            ast_free(n->bin.right);
            break;

        case AST_UNOP:
            ast_free(n->unop.operand);
            break;

        case AST_ASSIGN:
            ast_free(n->assign.lhs);
            ast_free(n->assign.rhs);
            break;

        case AST_BLOCK:
            if (n->blockStmts) {
                for (ASTNode *stmt : *n->blockStmts)
                    ast_free(stmt);
                delete n->blockStmts;
            }
            break;

        case AST_IF:
            ast_free(n->ifnode.cond);
            ast_free(n->ifnode.thenBranch);
            ast_free(n->ifnode.elseBranch);
            break;

        case AST_TERNARY:
            ast_free(n->ternary.cond);
            ast_free(n->ternary.thenExpr);
            ast_free(n->ternary.elseExpr);
            break;

        case AST_FOR:
            ast_free(n->fornode.body);
            ast_free(n->fornode.iterable);
            free(n->fornode.iterator_var_name);
            break;

        case AST_FN:
            free(n->fn_def.name);
            free(n->fn_def.owner);
            free(n->fn_def.symbolName);
            free(n->fn_def.declaredClassName);
            for (int i = 0; i < n->fn_def.paramCount; i++) {
                free(n->fn_def.params[i].name);
            }
            free(n->fn_def.params);
            ast_free(n->fn_def.body);
            break;

        case AST_CALL:
            free(n->call.name);
            free(n->call.resolvedName);
            free(n->call.staticOwner);
            if (n->call.args) {
                for (ASTNode *arg : *n->call.args)
                    ast_free(arg);
                delete n->call.args;
            }
            ast_free(n->call.receiver);
            break;

        case AST_RETURN:
            ast_free(n->ret.value);
            break;

        case AST_FIELD:
            ast_free(n->field.defaultField);
            delete n->field.name;
            break;

        case AST_CLASS:
            free(n->classDecl.name);
            if (n->classDecl.fields) {
                for (ASTNode *f : *n->classDecl.fields) ast_free(f);
                delete n->classDecl.fields;
            }
            if (n->classDecl.methods) {
                for (ASTNode *m : *n->classDecl.methods) ast_free(m);
                delete n->classDecl.methods;
            }
            if (n->classDecl.staticFields) {
                for (ASTNode *sf : *n->classDecl.staticFields) ast_free(sf);
                delete n->classDecl.staticFields;
            }
            break;

        case AST_CLASS_INIT:
            free(n->classInit.name);
            if (n->classInit.fields) {
                for (ASTNode *f : *n->classInit.fields) ast_free(f);
                delete n->classInit.fields;
            }
            break;

        case AST_NEW:
            free(n->newExpr.className);
            if (n->newExpr.args) {
                for (ASTNode *a : *n->newExpr.args) ast_free(a);
                delete n->newExpr.args;
            }
            if (n->newExpr.fields) {
                for (ASTNode *f : *n->newExpr.fields) ast_free(f);
                delete n->newExpr.fields;
            }
            ast_free(n->newExpr.arraySize);
            break;

        case AST_DELETE:
            ast_free(n->deleteExpr.operand);
            break;

        case AST_MEMBER:
            ast_free(n->member.target);
            delete n->member.name;
            break;

        case AST_STATIC_MEMBER:
            free(n->staticMember.className);
            delete n->staticMember.name;
            break;

        case AST_BOOL:
            free(n->literal.raw);
            break;

        default:
            break;
    }

    free(n);
}

ASTNode *cloneComparisonOperand(const ASTNode *source);

std::vector<ASTNode *> *cloneNodeList(const std::vector<ASTNode *> *source) {
    if (!source)
        return nullptr;
    auto *copy = new std::vector<ASTNode *>();
    copy->reserve(source->size());
    for (ASTNode *item : *source)
        copy->push_back(cloneComparisonOperand(item));
    return copy;
}

ASTNode *cloneComparisonOperand(const ASTNode *source) {
    if (!source)
        return nullptr;
    ASTNode *copy = new ASTNode;
    *copy = *source;
    switch (source->kind) {
    case AST_VAR:
        copy->var = strdup(source->var);
        break;
    case AST_NUM:
    case AST_STR:
    case AST_CHAR:
    case AST_BOOL:
        copy->literal.raw = source->literal.raw
                                ? strdup(source->literal.raw)
                                : nullptr;
        break;
    case AST_NULL:
        break;
    case AST_BINOP:
        copy->bin.left = cloneComparisonOperand(source->bin.left);
        copy->bin.right = cloneComparisonOperand(source->bin.right);
        break;
    case AST_UNOP:
        copy->unop.operand = cloneComparisonOperand(source->unop.operand);
        break;
    case AST_BLOCK:
        copy->blockStmts = cloneNodeList(source->blockStmts);
        break;
    case AST_MEMBER:
        copy->member.target = cloneComparisonOperand(source->member.target);
        copy->member.name = source->member.name
                                ? new std::string(*source->member.name)
                                : nullptr;
        break;
    case AST_INDEX: {
        copy->index.target = cloneComparisonOperand(source->index.target);
        copy->index.idx = nullptr;
        SA::idxExpr **tail = &copy->index.idx;
        for (const SA::idxExpr *idx = source->index.idx; idx;
             idx = idx->next) {
            auto *clonedIndex = new SA::idxExpr;
            clonedIndex->exprNode = cloneComparisonOperand(idx->exprNode);
            clonedIndex->depth = idx->depth;
            clonedIndex->isglobal = idx->isglobal;
            clonedIndex->next = nullptr;
            *tail = clonedIndex;
            tail = &clonedIndex->next;
        }
        break;
    }
    case AST_CALL:
        copy->call.name = source->call.name ? strdup(source->call.name) : nullptr;
        copy->call.resolvedName = source->call.resolvedName
                                      ? strdup(source->call.resolvedName)
                                      : nullptr;
        copy->call.staticOwner = source->call.staticOwner
                                     ? strdup(source->call.staticOwner)
                                     : nullptr;
        copy->call.args = cloneNodeList(source->call.args);
        copy->call.receiver = cloneComparisonOperand(source->call.receiver);
        break;
    case AST_NEW:
        copy->newExpr.className = source->newExpr.className
                                      ? strdup(source->newExpr.className)
                                      : nullptr;
        copy->newExpr.args = cloneNodeList(source->newExpr.args);
        copy->newExpr.fields = cloneNodeList(source->newExpr.fields);
        copy->newExpr.arraySize = cloneComparisonOperand(source->newExpr.arraySize);
        break;
    case AST_CLASS_INIT:
        copy->classInit.name = source->classInit.name
                                   ? strdup(source->classInit.name)
                                   : nullptr;
        copy->classInit.fields = cloneNodeList(source->classInit.fields);
        break;
    case AST_LIST:
        copy->list.elements = cloneNodeList(source->list.elements);
        break;
    case AST_TERNARY:
        copy->ternary.cond = cloneComparisonOperand(source->ternary.cond);
        copy->ternary.thenExpr = cloneComparisonOperand(source->ternary.thenExpr);
        copy->ternary.elseExpr = cloneComparisonOperand(source->ternary.elseExpr);
        break;
    default:
        delete copy;
        return nullptr;
    }
    return copy;
}
ASTNode *rightmostComparison(ASTNode *node) {
    while (node && node->isComparisonChain && node->kind == AST_BINOP &&
           node->bin.op == OP_AND)
        node = node->bin.right;
    return node;
}