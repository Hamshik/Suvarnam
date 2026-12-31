#include "shared/nodes.h"

ASTNode *newFn(const char *name, SA::Param *params, int paramCount, SA::Type *ret_type, ASTNode *body, SA::Location loc){
    ASTNode *node = new ASTNode(AST_FN);
    auto &fn_def = node->as<ASTFnDef>();
    fn_def.name = name ? name : "";
    fn_def.otherInfo->symbolName = fn_def.name;
    fn_def.otherInfo->isStatic = false;
    fn_def.otherInfo->access = ACCESS_PUBLIC;
    fn_def.otherInfo->hasExplicitAccess = false;
    fn_def.params = new std::vector<SA::Param>();
    if (params && paramCount > 0)
        fn_def.params->assign(params, params + paramCount);
    fn_def.body = body;
    node->type = ret_type; // The type of a function definition is its return type
    node->loc = loc;
    return node;
}

ASTNode* newFnCall(const char *name, std::vector<ASTNode*> *args, SA::Location loc){
    ASTNode *node = new ASTNode(AST_CALL);
    auto &call = node->as<ASTCall>();
    call.name = name ? name : "";
    call.args = args;
    call.otherInfo->receiver = nullptr;
    node->type = new SA::Type(UNKNOWN, NULL); // To be resolved by semantic pass
    node->loc = loc;
    return node;
}

ASTNode *newMethodCall(ASTNode *receiver, const char *name, std::vector<ASTNode*> *args,
                       SA::Location loc) {
    ASTNode *node = newFnCall(name, args, loc);
    node->as<ASTCall>().otherInfo->receiver = receiver;
    return node;
}

ASTNode *newStaticMethodCall(const char *className, const char *name,
                             std::vector<ASTNode*> *args, SA::Location loc) {
    ASTNode *node = newFnCall(name, args, loc);
    node->as<ASTCall>().otherInfo->staticOwner = className ? className : "";
    return node;
}

ASTNode* newRet(ASTNode *value, SA::Location loc) {
    ASTNode *node = new ASTNode(AST_RETURN);
    node->as<ASTRet>().value = value;
    node->type = value ? value->type : NULL;
    node->loc = loc;
    return node;
}
