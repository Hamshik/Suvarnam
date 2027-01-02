#include "shared/enums.h"
#include "shared/structs.h"
#include "ast/ast.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

void setFnModifiers(ASTNode *fn, bool isStatic, AccessLevel access,
                    bool hasExplicitAccess) {
    if (!fn || fn->kind != AST_FN)
        return;
    auto &fn_def = fn->as<ASTFnDef>();
    fn_def.otherInfo->isStatic = isStatic;
    fn_def.otherInfo->access = access;
    fn_def.otherInfo->hasExplicitAccess = hasExplicitAccess;
}

void markClassMethod(ASTNode *fn, const char *className) {
    if (!fn || fn->kind != AST_FN || !className)
        return;
    fn->as<ASTFnDef>().otherInfo->declaredClassName = className;
}

ASTNode *newAccessLabel(AccessLevel access, SA::Location loc) {
    ASTNode *node = makeASTNode(AST_ACCESS_LABEL);
    node->as<ASTAccessLabel>().access = access;
    node->loc = loc;
    return node;
}

ASTNode *newStaticMember(const char *className, const char *name,
                         SA::Location loc) {
    ASTNode *node = makeASTNode(AST_STATIC_MEMBER);
    auto &sm = node->as<ASTStaticMember>();
    sm.className = className ? className : "";
    sm.name = name ? name : "";
    sm.is_mutable = false;
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}

void partitionClassMembers(std::vector<ASTNode*> *members,
                           struct ClassMemberLists &lists,
                           const char *className);

ASTNode *newClass(const char *name, std::vector<ASTNode*> *members, SA::Location loc) {
    ASTNode* node = makeASTNode(AST_CLASS);
    auto &classDecl = node->as<ASTClassDecl>();
    classDecl.name = name ? name : "";
    ClassMemberLists lists;
    lists.fields = new std::vector<ASTNode*>();
    lists.methods = new std::vector<ASTNode*>();
    lists.staticFields = new std::vector<ASTNode*>();
    partitionClassMembers(members, lists, name);
    if (lists.fields) { classDecl.fields = std::move(*lists.fields); delete lists.fields; }
    if (lists.methods) { classDecl.methods = std::move(*lists.methods); delete lists.methods; }
    if (lists.staticFields) { classDecl.staticFields = std::move(*lists.staticFields); delete lists.staticFields; }
    node->type = nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newClassInit(const char* name, std::vector<ASTNode*>* fields, SA::Location loc) {
    ASTNode* node = makeASTNode(AST_CLASS_INIT);
    auto &classInit = node->as<ASTClassInit>();
    classInit.name = name ? name : "";
    if (fields) { classInit.fields = std::move(*fields); delete fields; }
    node->type = SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(name), nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newNewExpr(const char *className, std::vector<ASTNode*> *args, bool isMutable,
                    SA::Location loc) {
    ASTNode *node = makeASTNode(AST_NEW);
    auto &newExpr = node->as<ASTNewExpr>();
    newExpr.className = className ? className : "";
    if (args) { newExpr.args = std::move(*args); delete args; }
    newExpr.arraySize = nullptr;
    newExpr.isMutable = isMutable;
    newExpr.isAggregate = false;
    newExpr.isArray = false;
    newExpr.isPointerArray = false;
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newNewPointerArrayExpr(const char *className, ASTNode *arraySize,
                                SA::Location loc) {
    ASTNode *node = newNewArrayExpr(className, nullptr, false, arraySize, loc);
    node->as<ASTNewExpr>().isPointerArray = true;
    return node;
}

ASTNode *newNewArrayExpr(const char *className, std::vector<ASTNode*> *args, bool isMutable,
                         ASTNode *arraySize, SA::Location loc) {
    ASTNode *node = newNewExpr(className, args, isMutable, loc);
    auto &newExpr = node->as<ASTNewExpr>();
    newExpr.isArray = true;
    newExpr.arraySize = arraySize;
    return node;
}

ASTNode *newNewAggregate(const char *className, std::vector<ASTNode*> *fields,
                         bool isMutable, SA::Location loc) {
    ASTNode *node = newNewExpr(className, nullptr, isMutable, loc);
    auto &newExpr = node->as<ASTNewExpr>();
    if (fields) { newExpr.fields = std::move(*fields); delete fields; }
    newExpr.isAggregate = true;
    return node;
}

ASTNode *newDelete(ASTNode *operand, bool isArray, bool isPointerArray,
                   SA::Location loc) {
    ASTNode *node = makeASTNode(AST_DELETE);
    auto &del = node->as<ASTDeleteExpr>();
    del.operand = operand;
    del.isArray = isArray;
    del.isPointerArray = isPointerArray;
    del.isStackPtrList = false;
    node->type = SA::currentArena().make<SA::Type>(VOID, nullptr);
    node->loc = loc;
    return node;
}

ASTNode* newMember(ASTNode* target, const char* name, SA::Location loc) {
    ASTNode* node = makeASTNode(AST_MEMBER);
    auto &member = node->as<ASTMember>();
    member.target = target;
    member.name = name ? name : "";
    member.index = 0;
    member.is_mutable = false;
    member.is_static = false;
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}


ASTNode* newField(SA::Type *type, ASTNode* defaultField, const std::string& name, SA::Location loc) {
    ASTNode* node = makeASTNode(AST_FIELD);
    node->type = type;
    auto &field = node->as<ASTField>();
    field.defaultField = defaultField;
    field.name = name;
    field.isStatic = false;
    field.access = ACCESS_PRIVATE;
    field.hasExplicitAccess = false;
    node->ismut = false;
    node->loc = loc;
    return node;
}
