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

ASTNode *newNull(SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_NULL;
    node->type = new SA::Type(PTR, nullptr);
    node->loc = loc;
    return node;
}

ASTNode *newTernary(ASTNode *cond, ASTNode *thenExpr, ASTNode *elseExpr,
                    SA::Location loc) {
    ASTNode *node = new ASTNode;
    node->kind = AST_TERNARY;
    node->type = new SA::Type(UNKNOWN, nullptr);
    node->ternary.cond = cond;
    node->ternary.thenExpr = thenExpr;
    node->ternary.elseExpr = elseExpr;
    node->loc = loc;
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

static ASTNode *cloneComparisonOperand(const ASTNode *source) {
    if (!source)
        return nullptr;
    ASTNode *copy = new ASTNode;
    *copy = *source;
    switch (source->kind) {
    case AST_VAR:
        copy->var = strdup(source->var);
        break;
    case AST_NUM:
    case AST_STR:
    case AST_CHAR:
    case AST_BOOL:
        copy->literal.raw = source->literal.raw
                                ? strdup(source->literal.raw)
                                : nullptr;
        break;
    case AST_NULL:
        break;
    case AST_BINOP:
        copy->bin.left = cloneComparisonOperand(source->bin.left);
        copy->bin.right = cloneComparisonOperand(source->bin.right);
        break;
    case AST_UNOP:
        copy->unop.operand = cloneComparisonOperand(source->unop.operand);
        break;
    case AST_SEQ:
        copy->seq.a = cloneComparisonOperand(source->seq.a);
        copy->seq.b = cloneComparisonOperand(source->seq.b);
        break;
    case AST_MEMBER:
        copy->member.target = cloneComparisonOperand(source->member.target);
        copy->member.name = source->member.name
                                ? new std::string(*source->member.name)
                                : nullptr;
        break;
    case AST_INDEX: {
        copy->index.target = cloneComparisonOperand(source->index.target);
        copy->index.idx = nullptr;
        SA::idxExpr **tail = &copy->index.idx;
        for (const SA::idxExpr *idx = source->index.idx; idx;
             idx = idx->next) {
            auto *clonedIndex = new SA::idxExpr;
            clonedIndex->exprNode = cloneComparisonOperand(idx->exprNode);
            clonedIndex->depth = idx->depth;
            clonedIndex->isglobal = idx->isglobal;
            clonedIndex->next = nullptr;
            *tail = clonedIndex;
            tail = &clonedIndex->next;
        }
        break;
    }
    case AST_CALL:
        copy->call.name = source->call.name ? strdup(source->call.name) : nullptr;
        copy->call.resolvedName = source->call.resolvedName
                                      ? strdup(source->call.resolvedName)
                                      : nullptr;
        copy->call.staticOwner = source->call.staticOwner
                                     ? strdup(source->call.staticOwner)
                                     : nullptr;
        copy->call.args = cloneComparisonOperand(source->call.args);
        copy->call.receiver = cloneComparisonOperand(source->call.receiver);
        break;
    case AST_NEW:
        copy->newExpr.className = source->newExpr.className
                                      ? strdup(source->newExpr.className)
                                      : nullptr;
        copy->newExpr.args = cloneComparisonOperand(source->newExpr.args);
        copy->newExpr.fields = cloneComparisonOperand(source->newExpr.fields);
        copy->newExpr.arraySize = cloneComparisonOperand(source->newExpr.arraySize);
        break;
    case AST_CLASS_INIT:
        copy->classInit.name = source->classInit.name
                                   ? strdup(source->classInit.name)
                                   : nullptr;
        copy->classInit.fields = cloneComparisonOperand(source->classInit.fields);
        break;
    case AST_LIST:
        copy->list.elements = cloneComparisonOperand(source->list.elements);
        break;
    case AST_TERNARY:
        copy->ternary.cond = cloneComparisonOperand(source->ternary.cond);
        copy->ternary.thenExpr = cloneComparisonOperand(source->ternary.thenExpr);
        copy->ternary.elseExpr = cloneComparisonOperand(source->ternary.elseExpr);
        break;
    default:
        delete copy;
        return nullptr;
    }
    return copy;
}

static ASTNode *rightmostComparison(ASTNode *node) {
    while (node && node->isComparisonChain && node->kind == AST_BINOP &&
           node->bin.op == OP_AND)
        node = node->bin.right;
    return node;
}

ASTNode *newComparisonExpr(ASTNode *left, ASTNode *right, SA::Location loc,
                           OP_kind_t op) {
    if (!left || !right)
        return nullptr;
    if (left->isComparisonChain) {
        ASTNode *previous = rightmostComparison(left);
        ASTNode *middle = previous && previous->kind == AST_BINOP
                              ? cloneComparisonOperand(previous->bin.right)
                              : nullptr;
        if (middle) {
            ASTNode *nextComparison = newBinop(middle, right, loc, op);
            nextComparison->isComparisonChain = true;
            ASTNode *chain = newBinop(left, nextComparison, loc, OP_AND);
            chain->isComparisonChain = true;
            return chain;
        }
    }
    ASTNode *comparison = newBinop(left, right, loc, op);
    comparison->isComparisonChain = true;
    return comparison;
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
    node->fn_def.declaredClassName = nullptr;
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
