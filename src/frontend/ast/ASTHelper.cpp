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

        case AST_SEQ:
            ast_free(n->seq.a);
            ast_free(n->seq.b);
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
            ast_free(n->call.args);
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
            ast_free(n->classDecl.fields);
            ast_free(n->classDecl.methods);
            ast_free(n->classDecl.staticFields);
            break;

        case AST_CLASS_INIT:
            free(n->classInit.name);
            ast_free(n->classInit.fields);
            break;

        case AST_NEW:
            free(n->newExpr.className);
            ast_free(n->newExpr.args);
            ast_free(n->newExpr.fields);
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
