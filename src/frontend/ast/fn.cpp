#include "shared/nodes.h"

ASTNode *newFn(const char *name, SA::Param *params, int paramCount, SA::Type *ret_type, ASTNode *body, SA::Location loc){
    ASTNode *node = new ASTNode;
    node->kind = AST_FN;
    node->fn_def.name = strdup(name);
    node->fn_def.owner = nullptr;
    node->fn_def.symbolName = strdup(name);
    node->fn_def.declaredClassName = nullptr;
    node->fn_def.isStatic = false;
    node->fn_def.access = ACCESS_PUBLIC;
    node->fn_def.hasExplicitAccess = false;
    node->fn_def.params = params;
    node->fn_def.paramCount = paramCount;
    node->type = ret_type;
    node->fn_def.body = body;
    node->type = ret_type; // The type of a function definition is its return type
    node->loc = loc;
    return node;
}

ASTNode* newFnCall(const char *name, std::vector<ASTNode*> *args, SA::Location loc){
    ASTNode *node = new ASTNode;
    node->kind = AST_CALL;
    node->call.name = strdup(name);
    node->call.resolvedName = nullptr;
    node->call.staticOwner = nullptr;
    node->call.args = args;
    node->call.receiver = nullptr;
    node->type = new SA::Type(UNKNOWN, NULL); // To be resolved by semantic pass
    node->loc = loc;
    return node;
}

ASTNode *newMethodCall(ASTNode *receiver, const char *name, std::vector<ASTNode*> *args,
                       SA::Location loc) {
    ASTNode *node = newFnCall(name, args, loc);
    node->call.receiver = receiver;
    return node;
}

ASTNode *newStaticMethodCall(const char *className, const char *name,
                             std::vector<ASTNode*> *args, SA::Location loc) {
    ASTNode *node = newFnCall(name, args, loc);
    node->call.staticOwner = strdup(className);
    return node;
}

ASTNode* newRet(ASTNode *value, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_RETURN;
    node->ret.value = value;
    node->type = value ? value->type : NULL;
    node->loc = loc;
    return node;
}
