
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
            const auto &accessLabel = member->as<ASTAccessLabel>();
            lists.fieldAccess = accessLabel.access;
            lists.methodAccess = accessLabel.access;
            delete member;
            continue;
        }
        if (member->kind == AST_FIELD) {
            auto &field = member->as<ASTField>();
            if (!field.hasExplicitAccess)
                field.access = lists.fieldAccess;
            appendClassMember(field.isStatic ? lists.staticFields
                                             : lists.fields,
                              member);
            continue;
        }
        if (member->kind != AST_FN)
            continue;

        auto &fn_def = member->as<ASTFnDef>();
        if (!fn_def.declaredClassName.empty()) {
            if (fn_def.declaredClassName != className)
                panic(member->loc, PARSE_SYNTAX,
                      "Constructor or destructor name must match its class");
            fn_def.declaredClassName.clear();
        }

        if (!fn_def.hasExplicitAccess)
            fn_def.access = lists.methodAccess;
        fn_def.owner = className ? className : "";
        fn_def.symbolName = fn_def.owner + "::" + fn_def.name;

        if (!fn_def.isStatic) {
            const int oldCount = fn_def.paramCount;
            auto *params = (SA::Param *)calloc((size_t)oldCount + 1,
                                                sizeof(SA::Param));
            params[0].name = strdup("self");
            auto *classType = new SA::Type(new std::string(className), nullptr);
            params[0].type = new SA::Type(PTR, classType);
            for (int index = 0; index < oldCount; ++index)
                params[index + 1] = fn_def.params[index];
            free(fn_def.params);
            fn_def.params = params;
            fn_def.paramCount = oldCount + 1;
        }
        appendClassMember(lists.methods, member);
    }
    delete members;
}

ASTNode* newEnum(ASTNode* name, std::vector<ASTNode*>* enumArgs, SA::Location loc, bool isClass, std::vector<ASTNode*>* classMembers){
    ASTNode* node = new ASTNode(AST_ENUM);
    auto &enums = node->as<ASTEnum>();
    enums.name = name;
    enums.fields = enumArgs ? enumArgs : new std::vector<ASTNode*>();
    enums.isClass = isClass;
    enums.classNode =
        isClass && name && name->kind == AST_VAR && !name->as<std::string>().empty()
            ? newClass(name->as<std::string>().c_str(), classMembers, loc)
            : nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newEnumIdent(ASTNode* name, ASTNode* value, SA::Location loc){
    ASTNode *node = new ASTNode(AST_ENUM_IDENT);
    auto &assign = node->as<ASTAssign>();
    assign.lhs = name;
    assign.rhs = value;
    assign.op = OP_ASSIGN;
    assign.isDec = true;
    node->ismut = false;
    node->type = nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newEnumClassIdent(ASTNode* name, std::vector<ASTNode*>* args, SA::Location loc){
    ASTNode* node = new ASTNode(AST_ENUM_WITH_ARGS_IDENT);
    node->type = new SA::Type(UNKNOWN, NULL);
    auto &call = node->as<ASTCall>();
    call.args = args;
    call.name = name->as<ASTLiteral>().raw;
    node->loc = loc;
    return node;
}