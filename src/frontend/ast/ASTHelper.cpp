#include "shared/enums.h"
#include "shared/structs.h"
#include <stdlib.h>
#include <type_traits>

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
            for (ASTNode *stmt : block.stmts)
                ast_free(stmt);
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
            ast_free(fn_def.body);
            break;
        }

        case AST_CALL: {
            auto &call = n->as<ASTCall>();
            for (ASTNode *arg : call.args)
                ast_free(arg);
            if (call.otherInfo)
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
            for (ASTNode *f : classDecl.fields) ast_free(f);
            for (ASTNode *m : classDecl.methods) ast_free(m);
            for (ASTNode *sf : classDecl.staticFields) ast_free(sf);
            break;
        }

        case AST_CLASS_INIT: {
            auto &classInit = n->as<ASTClassInit>();
            for (ASTNode *f : classInit.fields) ast_free(f);
            break;
        }

        case AST_NEW: {
            auto &newExpr = n->as<ASTNewExpr>();
            for (ASTNode *a : newExpr.args) ast_free(a);
            for (ASTNode *f : newExpr.fields) ast_free(f);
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

}

ASTNode *cloneComparisonOperand(const ASTNode *source);

std::vector<ASTNode *> cloneNodeList(const std::vector<ASTNode *> &source) {
    std::vector<ASTNode *> copy;
    copy.reserve(source.size());
    for (ASTNode *item : source)
        copy.push_back(cloneComparisonOperand(item));
    return copy;
}

ASTNode *cloneComparisonOperand(const ASTNode *source) {
    if (!source)
        return nullptr;
    ASTNode *copy = makeASTNode(source->kind);
    std::visit(
        [&](auto destinationPayload) {
          if constexpr (std::is_pointer_v<decltype(destinationPayload)>) {
            using Payload = std::remove_pointer_t<decltype(destinationPayload)>;
            if (destinationPayload) {
              if (auto sourcePayload =
                      std::get_if<Payload *>(&source->data))
                *destinationPayload = **sourcePayload;
            }
          }
        },
        copy->data);
    copy->type = source->type;
    copy->loc = source->loc;
    copy->isglobal = source->isglobal;
    copy->is_variadic = source->is_variadic;
    copy->isDynamic = source->isDynamic;
    copy->isComparisonChain = source->isComparisonChain;
    copy->ismut = source->ismut;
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
        if (srcCall.otherInfo) {
            dstCall.otherInfo = SA::currentArena().make<ColdCall>(*srcCall.otherInfo);
            dstCall.otherInfo->receiver =
                cloneComparisonOperand(srcCall.otherInfo->receiver);
        }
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
