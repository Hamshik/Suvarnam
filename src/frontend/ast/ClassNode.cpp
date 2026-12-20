#include "shared/enums.h"
#include "shared/structs.h"
#include "ast/ast.h"
#include "utils/error_handler/error.h"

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

namespace {
struct ClassMemberLists {
    ASTNode *fields = nullptr;
    ASTNode *methods = nullptr;
    ASTNode *staticFields = nullptr;
    AccessLevel fieldAccess = ACCESS_PRIVATE;
    AccessLevel methodAccess = ACCESS_PUBLIC;
};

void appendClassMember(ASTNode *&list, ASTNode *member) {
    if (!member)
        return;
    list = list ? newSeq(list, member) : member;
}

void partitionClassMembers(ASTNode *member, ClassMemberLists &lists,
                           const char *className) {
    if (!member)
        return;
    if (member->kind == AST_SEQ) {
        partitionClassMembers(member->seq.a, lists, className);
        partitionClassMembers(member->seq.b, lists, className);
        free(member);
        return;
    }
    if (member->kind == AST_ACCESS_LABEL) {
        lists.fieldAccess = member->accessLabel.access;
        lists.methodAccess = member->accessLabel.access;
        free(member);
        return;
    }
    if (member->kind == AST_FIELD) {
        if (!member->field.hasExplicitAccess)
            member->field.access = lists.fieldAccess;
        appendClassMember(member->field.isStatic ? lists.staticFields
                                                : lists.fields,
                          member);
        return;
    }
    if (member->kind != AST_FN)
        return;

    if (member->fn_def.declaredClassName) {
        if (strcmp(member->fn_def.declaredClassName, className) != 0)
            panic(member->loc, PARSE_SYNTAX,
                  "Constructor or destructor name must match its class");
        free(member->fn_def.declaredClassName);
        member->fn_def.declaredClassName = nullptr;
    }

    if (!member->fn_def.hasExplicitAccess)
        member->fn_def.access = lists.methodAccess;
    member->fn_def.owner = strdup(className);
    free(member->fn_def.symbolName);
    const size_t symbolLength = strlen(className) + strlen(member->fn_def.name) + 3;
    member->fn_def.symbolName = (char *)malloc(symbolLength);
    snprintf(member->fn_def.symbolName, symbolLength, "%s::%s", className,
             member->fn_def.name);

    if (!member->fn_def.isStatic) {
        const int oldCount = member->fn_def.paramCount;
        auto *params = (SA::Param *)calloc((size_t)oldCount + 1,
                                            sizeof(SA::Param));
        params[0].name = strdup("self");
        auto *classType = new SA::Type(new std::string(className), nullptr);
        params[0].type = new SA::Type(PTR, classType);
        for (int index = 0; index < oldCount; ++index)
            params[index + 1] = member->fn_def.params[index];
        free(member->fn_def.params);
        member->fn_def.params = params;
        member->fn_def.paramCount = oldCount + 1;
    }
    appendClassMember(lists.methods, member);
}
} // namespace

ASTNode *newClass(const char *name, ASTNode *members, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_CLASS;
    node->classDecl.name = strdup(name);
    ClassMemberLists lists;
    partitionClassMembers(members, lists, name);
    node->classDecl.fields = lists.fields;
    node->classDecl.methods = lists.methods;
    node->classDecl.staticFields = lists.staticFields;
    node->type = nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newClassInit(const char* name, ASTNode* fields, SA::Location loc) {
    ASTNode* node = new ASTNode;
    node->kind = AST_CLASS_INIT;
    node->classInit.name = strdup(name);
    node->classInit.fields = fields;
    node->type = new SA::Type(new std::string(name), nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newNewExpr(const char *className, ASTNode *args, bool isMutable,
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

ASTNode *newNewArrayExpr(const char *className, ASTNode *args, bool isMutable,
                         ASTNode *arraySize, SA::Location loc) {
    ASTNode *node = newNewExpr(className, args, isMutable, loc);
    node->newExpr.isArray = true;
    node->newExpr.arraySize = arraySize;
    return node;
}

ASTNode *newNewAggregate(const char *className, ASTNode *fields,
                         bool isMutable, SA::Location loc) {
    ASTNode *node = newNewExpr(className, nullptr, isMutable, loc);
    node->newExpr.fields = fields;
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
