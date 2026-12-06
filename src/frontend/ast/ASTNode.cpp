#include "shared/enums.h"
#include "shared/structs.h"
#include "ast/ast.h"
#include <stdio.h>
#include <string.h>



ASTNode* newNum(const char *rawval, DataTypes datatype, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_NUM;
    node->type = new SA::Type(datatype, NULL);
    if (node->type) node->type->size = 0; // Initialize to prevent garbage values
    node->loc = loc;
    node->literal.raw = strdup(rawval);
    return node;
}

ASTNode *newStr(char *rawval, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_STR;
    node->type = new SA::Type(STRINGS, NULL);
    if (node->type) node->type->size = strlen(rawval);
    node->loc = loc;
    node->literal.raw = strdup(rawval);
    return node;
}

ASTNode *newChar(const char *bytes, size_t len, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_CHAR;
    node->type = new SA::Type(CHARACTER, NULL);
    node->loc = loc;
    node->literal.len = len;
    node->literal.raw = new char[len+1];
    if (node->literal.raw && bytes) {
        memcpy(node->literal.raw, bytes, len);
        node->literal.raw[len] = '\0';
    }
    return node;
}

ASTNode* newBool(bool val, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_BOOL;
    node->type = new SA::Type(BOOL, NULL);
    if (node->type) node->type->size = 1;
    node->loc = loc;
    node->literal.raw = strdup(val ? "true" : "false");
    return node;
}

ASTNode* newVar(const char *name, DataTypes datatype, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_VAR;
    node->isglobal = name[0] == '@';
    node->var = strdup(node->isglobal ? name+1 : name);
    node->type = new SA::Type(datatype, NULL);
    if (node->type) node->type->size = 0;
    node->loc = loc;
    return node;
}

ASTNode* newUnop(ASTNode *operand, SA::Location loc, OP_kind_t op) {
    ASTNode *node = new ASTNode;
    node->kind = AST_UNOP;
    node->unop.op = op;
    // Unary ops usually inherit the type of the operand
    node->type = new SA::Type(operand->type->base, operand->type->inner);
    if (node->type) node->type->size = operand->type->size;
    node->unop.operand = operand;
    node->loc = loc;
    return node;
}

ASTNode* newBinop(ASTNode *left, ASTNode *right, SA::Location loc, OP_kind_t op) {
    ASTNode *node = new ASTNode;
    node->kind = AST_BINOP;
    node->type = new SA::Type(UNKNOWN, NULL); // Resolved during semantic analysis
    if (node->type) node->type->size = 0;
    node->bin.op = op;
    node->bin.left = left;
    node->bin.right = right;
    node->loc = loc;
    return node;
}

ASTNode* newAssign(ASTNode *lhs, ASTNode *rhs, SA::Type* datatype, bool is_mutable, SA::Location loc, OP_kind_t op) {
    ASTNode *node = new ASTNode;
    node->kind = AST_ASSIGN;
    node->assign.op = op;
    node->assign.lhs = lhs;
    node->assign.rhs = rhs;
    node->assign.isDec = false;
    node->type = datatype; // Already heap-allocated by the parser
    node->isDynamic = false;
    node->ismut = is_mutable;
    node->loc = loc;
    return node;
}

ASTNode* newSeq(ASTNode *a, ASTNode *b) {
    ASTNode *node = new ASTNode;
    node->kind = AST_SEQ;
    node->seq.a = a;
    node->seq.b = b;
    node->type = NULL; // Explicitly NULL as SEQ represents a block/flow, not a value
    return node;
}

ASTNode* newIf(ASTNode *cond, ASTNode *thenB, ASTNode *elseB, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_IF;
    node->ifnode.cond = cond;
    node->ifnode.thenBranch = thenB;
    node->ifnode.elseBranch = elseB;
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode* newFor(const char* var, ASTNode *interable, ASTNode *body, SA::Location loc, bool ismut) {
    ASTNode *node = new ASTNode;
    node->kind = AST_FOR;
    node->fornode.iterable = interable;
    node->fornode.body = body;
    node->fornode.iterator_var_name = strdup(var);
    node->type = NULL;
    node->fornode.isVarMut = ismut;
    node->loc = loc;
    return node;
}

ASTNode* newWhilw(ASTNode *cond, ASTNode *body, ASTNode* expr, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_WHILE;
    node->whilenode.cond = cond;
    node->whilenode.body = body;
    node->whilenode.expr = expr;
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode *newFn(const char *name, SA::Param *params, int paramCount, SA::Type *ret_type, ASTNode *body, SA::Location loc){
    ASTNode *node = new ASTNode;
    node->kind = AST_FN;
    node->fn_def.name = strdup(name);
    node->fn_def.owner = nullptr;
    node->fn_def.symbolName = strdup(name);
    node->fn_def.isStatic = false;
    node->fn_def.access = ACCESS_PUBLIC;
    node->fn_def.hasExplicitAccess = false;
    node->fn_def.params = params;
    node->fn_def.paramCount = paramCount;
    node->type = ret_type;
    // if(body->kind != AST_BLOCK)
    //     node->fn_def.body = null;
     node->fn_def.body = body;
    node->type = ret_type; // The type of a function definition is its return type
    node->loc = loc;
    return node;
}

ASTNode* newFnCall(const char *name, ASTNode *args, SA::Location loc){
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

ASTNode *newMethodCall(ASTNode *receiver, const char *name, ASTNode *args,
                       SA::Location loc) {
    ASTNode *node = newFnCall(name, args, loc);
    node->call.receiver = receiver;
    return node;
}

ASTNode *newStaticMethodCall(const char *className, const char *name,
                             ASTNode *args, SA::Location loc) {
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

ASTNode* newList(ASTNode *elements, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_LIST;
    node->list.elements = elements;
    node->list.count = 0; // Initialize to 0 to avoid massive unsigned underflow
    node->type = new SA::Type(LIST, NULL); // Base list type
    if (node->type) node->type->size = 0;
    node->loc = loc;
    return node;
}

ASTNode* newIdx(ASTNode *target, SA::idxExpr *index, bool islhs , SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_INDEX;
    node->index.target = target;
    node->index.idx = index;
    node->index.islhs = islhs;
    node->type = new SA::Type(UNKNOWN, NULL); // Sub-type resolved during semantic analysis
    node->loc = loc;
    return node;
}

ASTNode* newImport(const char *path, SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_IMPORT;
    node->importNode.path = strdup(path);
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode* newRange(ASTNode* start, ASTNode* end, ASTNode* step, bool isexslusive) {
    ASTNode* node = new ASTNode();
    node->kind = AST_RANGE;
    node->range.start = start;
    node->range.end = end;
    node->range.step = step; // Will be NULL if no step is provided
    node->type = new SA::Type(RANGE, NULL); // Initial type, semantic analysis will confirm
    node->range.isexslusive = isexslusive;
    return node;
}

ASTNode* newBreak(SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_BREAK;
    node->type = NULL;
    node->loc = loc;
    return node;
}

ASTNode* newCont(SA::Location loc){
    ASTNode* node = new ASTNode;
    node->kind = AST_CONTINUE;
    node->type = NULL;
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

void setFnModifiers(ASTNode *fn, bool isStatic, AccessLevel access,
                    bool hasExplicitAccess) {
    if (!fn || fn->kind != AST_FN)
        return;
    fn->fn_def.isStatic = isStatic;
    fn->fn_def.access = access;
    fn->fn_def.hasExplicitAccess = hasExplicitAccess;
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
