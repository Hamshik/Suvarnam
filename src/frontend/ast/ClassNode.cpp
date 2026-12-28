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
    fn->fn_def.isStatic = isStatic;
    fn->fn_def.access = access;
    fn->fn_def.hasExplicitAccess = hasExplicitAccess;
}

void markClassMethod(ASTNode *fn, const char *className) {
    if (!fn || fn->kind != AST_FN || !className)
        return;
    fn->fn_def.declaredClassName = strdup(className);
}

ASTNode *newAccessLabel(AccessLevel access, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_ACCESS_LABEL;
    node->accessLabel.access = access;
    node->loc = loc;
    return node;
}

ASTNode *newStaticMember(const char *className, const char *name,
                         SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_STATIC_MEMBER;
    node->staticMember.className = strdup(className);
    node->staticMember.name = new std::string(name);
    node->staticMember.is_mutable = false;
    node->type = new SA::Type(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}

void partitionClassMembers(std::vector<ASTNode*> *members,
                           struct ClassMemberLists &lists,
                           const char *className);

ASTNode *newClass(const char *name, std::vector<ASTNode*> *members, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_CLASS;
    node->classDecl.name = strdup(name);
    ClassMemberLists lists;
    lists.fields = new std::vector<ASTNode*>();
    lists.methods = new std::vector<ASTNode*>();
    lists.staticFields = new std::vector<ASTNode*>();
    partitionClassMembers(members, lists, name);
    node->classDecl.fields = lists.fields;
    node->classDecl.methods = lists.methods;
    node->classDecl.staticFields = lists.staticFields;
    node->type = nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newClassInit(const char* name, std::vector<ASTNode*>* fields, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_CLASS_INIT;
    node->classInit.name = strdup(name);
    node->classInit.fields = fields ? fields : new std::vector<ASTNode*>();
    node->type = new SA::Type(new std::string(name), nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newNewExpr(const char *className, std::vector<ASTNode*> *args, bool isMutable,
                    SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_NEW;
    node->newExpr.className = strdup(className);
    node->newExpr.args = args;
    node->newExpr.fields = nullptr;
    node->newExpr.arraySize = nullptr;
    node->newExpr.isMutable = isMutable;
    node->newExpr.isAggregate = false;
    node->newExpr.isArray = false;
    node->newExpr.isPointerArray = false;
    node->type = new SA::Type(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newNewPointerArrayExpr(const char *className, ASTNode *arraySize,
                                SA::Location loc) {
    ASTNode *node = newNewArrayExpr(className, nullptr, false, arraySize, loc);
    node->newExpr.isPointerArray = true;
    return node;
}

ASTNode *newNewArrayExpr(const char *className, std::vector<ASTNode*> *args, bool isMutable,
                         ASTNode *arraySize, SA::Location loc) {
    ASTNode *node = newNewExpr(className, args, isMutable, loc);
    node->newExpr.isArray = true;
    node->newExpr.arraySize = arraySize;
    return node;
}

ASTNode *newNewAggregate(const char *className, std::vector<ASTNode*> *fields,
                         bool isMutable, SA::Location loc) {
    ASTNode *node = newNewExpr(className, nullptr, isMutable, loc);
    node->newExpr.fields = fields ? fields : new std::vector<ASTNode*>();
    node->newExpr.isAggregate = true;
    return node;
}

ASTNode *newDelete(ASTNode *operand, bool isArray, bool isPointerArray,
                   SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_DELETE;
    node->deleteExpr.operand = operand;
    node->deleteExpr.isArray = isArray;
    node->deleteExpr.isPointerArray = isPointerArray;
    node->deleteExpr.isStackPtrList = false;
    node->type = new SA::Type(VOID, nullptr);
    node->loc = loc;
    return node;
}

ASTNode* newMember(ASTNode* target, const char* name, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_MEMBER;
    node->member.target = target;
    node->member.name = new std::string(name);
    node->member.index = 0;
    node->member.is_mutable = false;
    node->member.is_static = false;
    node->type = new SA::Type(UNKNOWN, nullptr);
    node->loc = loc;
    return node;
}


ASTNode* newField(SA::Type *type, ASTNode* defaultField, const std::string& name, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_FIELD;
    node->type = type;
    node->field.defaultField = defaultField;
    node->field.name = new std::string(name);
    node->field.isStatic = false;
    node->field.access = ACCESS_PRIVATE;
    node->field.hasExplicitAccess = false;
    node->ismut = false;
    node->loc = loc;
    return node;
}
