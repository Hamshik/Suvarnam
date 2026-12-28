
#include "ast/ast.h"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

void appendClassMember(std::vector<ASTNode*> *&list, ASTNode *member) {
    if (!member)
        return;
    if (!list)
        list = new std::vector<ASTNode*>();
    list->push_back(member);
}

void partitionClassMembers(std::vector<ASTNode*> *members,
                           ClassMemberLists &lists,
                           const char *className) {
    if (!members)
        return;
    for (ASTNode *member : *members) {
        if (!member)
            continue;
        if (member->kind == AST_ACCESS_LABEL) {
            lists.fieldAccess = member->accessLabel.access;
            lists.methodAccess = member->accessLabel.access;
            free(member);
            continue;
        }
        if (member->kind == AST_FIELD) {
            if (!member->field.hasExplicitAccess)
                member->field.access = lists.fieldAccess;
            appendClassMember(member->field.isStatic ? lists.staticFields
                                                     : lists.fields,
                              member);
            continue;
        }
        if (member->kind != AST_FN)
            continue;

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
    delete members;
}

ASTNode* newEnum(ASTNode* name, std::vector<ASTNode*>* enumArgs, SA::Location loc, bool isClass, std::vector<ASTNode*>* classMembers){
    ASTNode* node = new ASTNode;
    node->kind = AST_ENUM;
    node->enums.name = name;
    node->enums.fields = enumArgs ? enumArgs : new std::vector<ASTNode*>();
    node->enums.isClass = isClass;
    node->enums.classNode =
        isClass && name && name->var ? newClass(name->var, classMembers, loc)
                                     : nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newEnumIdent(ASTNode* name, ASTNode* value, SA::Location loc){
    ASTNode *node = new ASTNode;
    node->kind = AST_ENUM_IDENT;
    node->assign.lhs = name;
    node->assign.rhs = value;
    node->assign.op = OP_ASSIGN;
    node->assign.isDec = true;
    node->ismut = false;
    node->type = nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newEnumClassIdent(ASTNode* name, std::vector<ASTNode*>* args, SA::Location loc){
    ASTNode* node = new ASTNode;
    node->kind = AST_ENUM_WITH_ARGS_IDENT;
    node->type = new SA::Type(UNKNOWN, NULL);
    node->call.args = args;
    node->call.name = name->literal.raw;
    node->loc = loc;
    return node;
}