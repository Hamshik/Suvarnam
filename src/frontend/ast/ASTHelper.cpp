#include "shared/enums.h"
#include "shared/structs.h"
#include <stdlib.h>

void ast_free(ASTNode *n) {
    if (!n) return;

    switch (n->kind) {
        case AST_BINOP: {
            auto &bin = n->as<ASTBinop>();
            ast_free(bin.left);
            ast_free(bin.right);
            break;
        }

        case AST_UNOP:
            ast_free(n->as<ASTUnop>().operand);
            break;

        case AST_ASSIGN: {
            auto &assign = n->as<ASTAssign>();
            ast_free(assign.lhs);
            ast_free(assign.rhs);
            break;
        }

        case AST_BLOCK: {
            auto &block = n->as<ASTBlock>();
            if (block.stmts) {
                for (ASTNode *stmt : *block.stmts)
                    ast_free(stmt);
                delete block.stmts;
            }
            break;
        }

        case AST_IF: {
            auto &ifnode = n->as<ASTIf>();
            ast_free(ifnode.cond);
            ast_free(ifnode.thenBranch);
            ast_free(ifnode.elseBranch);
            break;
        }

        case AST_TERNARY: {
            auto &ternary = n->as<ASTTernary>();
            ast_free(ternary.cond);
            ast_free(ternary.thenExpr);
            ast_free(ternary.elseExpr);
            break;
        }

        case AST_FOR: {
            auto &fornode = n->as<ASTFor>();
            ast_free(fornode.body);
            ast_free(fornode.iterable);
            break;
        }

        case AST_FN: {
            auto &fn_def = n->as<ASTFnDef>();
            if (fn_def.params) {
                for (const SA::Param &param : *fn_def.params)
                    free(param.name);
                delete fn_def.params;
            }
            ast_free(fn_def.body);
            break;
        }

        case AST_CALL: {
            auto &call = n->as<ASTCall>();
            if (call.args) {
                for (ASTNode *arg : *call.args)
                    ast_free(arg);
                delete call.args;
            }
            ast_free(call.otherInfo->receiver);
            break;
        }

        case AST_RETURN:
            ast_free(n->as<ASTRet>().value);
            break;

        case AST_FIELD:
            ast_free(n->as<ASTField>().defaultField);
            break;

        case AST_CLASS: {
            auto &classDecl = n->as<ASTClassDecl>();
            if (classDecl.fields) {
                for (ASTNode *f : *classDecl.fields) ast_free(f);
                delete classDecl.fields;
            }
            if (classDecl.methods) {
                for (ASTNode *m : *classDecl.methods) ast_free(m);
                delete classDecl.methods;
            }
            if (classDecl.staticFields) {
                for (ASTNode *sf : *classDecl.staticFields) ast_free(sf);
                delete classDecl.staticFields;
            }
            break;
        }

        case AST_CLASS_INIT: {
            auto &classInit = n->as<ASTClassInit>();
            if (classInit.fields) {
                for (ASTNode *f : *classInit.fields) ast_free(f);
                delete classInit.fields;
            }
            break;
        }

        case AST_NEW: {
            auto &newExpr = n->as<ASTNewExpr>();
            if (newExpr.args) {
                for (ASTNode *a : *newExpr.args) ast_free(a);
                delete newExpr.args;
            }
            if (newExpr.fields) {
                for (ASTNode *f : *newExpr.fields) ast_free(f);
                delete newExpr.fields;
            }
            ast_free(newExpr.arraySize);
            break;
        }

        case AST_DELETE:
            ast_free(n->as<ASTDeleteExpr>().operand);
            break;

        case AST_MEMBER:
            ast_free(n->as<ASTMember>().target);
            break;

        default:
            break;
    }

    delete n;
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
    ASTNode *copy = new ASTNode(*source);
    switch (source->kind) {
    case AST_VAR:
    case AST_NUM:
    case AST_STR:
    case AST_CHAR:
    case AST_BOOL:
    case AST_NULL:
        break;
    case AST_BINOP: {
        auto &bin = copy->as<ASTBinop>();
        const auto &srcBin = source->as<ASTBinop>();
        bin.left = cloneComparisonOperand(srcBin.left);
        bin.right = cloneComparisonOperand(srcBin.right);
        break;
    }
    case AST_UNOP:
        copy->as<ASTUnop>().operand =
            cloneComparisonOperand(source->as<ASTUnop>().operand);
        break;
    case AST_BLOCK:
        copy->as<ASTBlock>().stmts =
            cloneNodeList(source->as<ASTBlock>().stmts);
        break;
    case AST_MEMBER:
        copy->as<ASTMember>().target =
            cloneComparisonOperand(source->as<ASTMember>().target);
        break;
    case AST_INDEX: {
        auto &dstIdx = copy->as<ASTIndex>();
        const auto &srcIdx = source->as<ASTIndex>();
        dstIdx.target = cloneComparisonOperand(srcIdx.target);
        dstIdx.idx = nullptr;
        SA::idxExpr **tail = &dstIdx.idx;
        for (const SA::idxExpr *idx = srcIdx.idx; idx;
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
    case AST_CALL: {
        auto &dstCall = copy->as<ASTCall>();
        const auto &srcCall = source->as<ASTCall>();
        dstCall.args = cloneNodeList(srcCall.args);
        dstCall.otherInfo->receiver = cloneComparisonOperand(srcCall.otherInfo->receiver);
        break;
    }
    case AST_NEW: {
        auto &dstNew = copy->as<ASTNewExpr>();
        const auto &srcNew = source->as<ASTNewExpr>();
        dstNew.args = cloneNodeList(srcNew.args);
        dstNew.fields = cloneNodeList(srcNew.fields);
        dstNew.arraySize = cloneComparisonOperand(srcNew.arraySize);
        break;
    }
    case AST_CLASS_INIT:
        copy->as<ASTClassInit>().fields =
            cloneNodeList(source->as<ASTClassInit>().fields);
        break;
    case AST_LIST:
        copy->as<ASTList>().elements =
            cloneNodeList(source->as<ASTList>().elements);
        break;
    case AST_TERNARY: {
        auto &dstTern = copy->as<ASTTernary>();
        const auto &srcTern = source->as<ASTTernary>();
        dstTern.cond = cloneComparisonOperand(srcTern.cond);
        dstTern.thenExpr = cloneComparisonOperand(srcTern.thenExpr);
        dstTern.elseExpr = cloneComparisonOperand(srcTern.elseExpr);
        break;
    }
    default:
        delete copy;
        return nullptr;
    }
    return copy;
}
ASTNode *rightmostComparison(ASTNode *node) {
    while (node && node->isComparisonChain && node->kind == AST_BINOP &&
           node->as<ASTBinop>().op == OP_AND)
        node = node->as<ASTBinop>().right;
    return node;
}
