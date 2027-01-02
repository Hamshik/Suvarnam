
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
        if (!fn_def.otherInfo->declaredClassName.empty()) {
            if (fn_def.otherInfo->declaredClassName != className)
                panic(member->loc, PARSE_SYNTAX,
                      "Constructor or destructor name must match its class");
            fn_def.otherInfo->declaredClassName.clear();
        }

        if (!fn_def.otherInfo->hasExplicitAccess)
            fn_def.otherInfo->access = lists.methodAccess;
        fn_def.otherInfo->owner = className ? className : "";
        fn_def.otherInfo->symbolName = fn_def.otherInfo->owner + "::" + fn_def.name;

        if (!fn_def.otherInfo->isStatic) {
            auto *classType = SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(className), nullptr);
            SA::Param selfParam;
            selfParam.name = strdup("self");
            selfParam.type = SA::currentArena().make<SA::Type>(PTR, classType);
            fn_def.params.insert(fn_def.params.begin(), selfParam);
        }
        appendClassMember(lists.methods, member);
    }
}

ASTNode* newEnum(ASTNode* name, std::vector<ASTNode*>* enumArgs, SA::Location loc, bool isClass, std::vector<ASTNode*>* classMembers){
    ASTNode* node = makeASTNode(AST_ENUM);
    auto &enums = node->as<ASTEnum>();
    enums.name = name;
    if (enumArgs) {
        enums.fields = std::move(*enumArgs);
        delete enumArgs;
    }
    enums.isClass = isClass;
    enums.classNode =
        isClass && name && name->kind == AST_VAR && !name->as<std::string>().empty()
            ? newClass(name->as<std::string>().c_str(), classMembers, loc)
            : nullptr;
    node->loc = loc;
    return node;
}

ASTNode* newEnumIdent(ASTNode* name, ASTNode* value, SA::Location loc){
    ASTNode *node = makeASTNode(AST_ENUM_IDENT);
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
    ASTNode* node = makeASTNode(AST_ENUM_WITH_ARGS_IDENT);
    node->type = SA::currentArena().make<SA::Type>(UNKNOWN, nullptr);
    auto &call = node->as<ASTCall>();
    if (args) {
        call.args = std::move(*args);
        delete args;
    }
    call.name = name->as<ASTLiteral>().raw;
    node->loc = loc;
    return node;
}
