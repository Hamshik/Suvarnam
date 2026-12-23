#pragma once

#include "shared/enums.h"

#include "shared/structs.h"
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
struct ClassMemberLists {
    ASTNode *fields = nullptr;
    ASTNode *methods = nullptr;
    ASTNode *staticFields = nullptr;
    AccessLevel fieldAccess = ACCESS_PRIVATE;
    AccessLevel methodAccess = ACCESS_PUBLIC;
};

/* Constructors */
ASTNode *newNum(const char *, DataTypes, SA::Location);
ASTNode *newStr(char *, SA::Location);
ASTNode *newChar(const char *, size_t, SA::Location);
ASTNode *newVar(const char *, DataTypes, SA::Location);
ASTNode *newBinop(ASTNode *, ASTNode *, SA::Location, OP_kind_t);
ASTNode *newComparisonExpr(ASTNode *, ASTNode *, SA::Location, OP_kind_t);
ASTNode *newUnop(ASTNode *, SA::Location, OP_kind_t);
ASTNode *newAssign(ASTNode *, ASTNode *, SA::Type *, bool, SA::Location, OP_kind_t);
ASTNode *newIf(ASTNode *, ASTNode *, ASTNode *, SA::Location);
ASTNode *newFor(const char *, ASTNode *, ASTNode *, SA::Location, bool);
ASTNode *newSeq(ASTNode *, ASTNode *);
ASTNode *newWhile(ASTNode *, ASTNode *, ASTNode *, SA::Location);
ASTNode *newBool(bool, SA::Location);
ASTNode *newNull(SA::Location);
ASTNode *newTernary(ASTNode *, ASTNode *, ASTNode *, SA::Location);
ASTNode *newFn(const char *, SA::Param *, int, SA::Type *, ASTNode *, SA::Location);
ASTNode *newFnCall(const char *, ASTNode *, SA::Location);
ASTNode *newMethodCall(ASTNode *, const char *, ASTNode *, SA::Location);
ASTNode *newStaticMethodCall(const char *, const char *, ASTNode *, SA::Location);
ASTNode *newRet(ASTNode *, SA::Location);
ASTNode *newImport(const char *, SA::Location);
ASTNode *newList(ASTNode *, SA::Location);
ASTNode *newIdx(ASTNode *, SA::idxExpr *, bool, SA::Location);
ASTNode *newRange(ASTNode *, ASTNode *, ASTNode *, bool);
ASTNode *newBreak(SA::Location);
ASTNode *newCont(SA::Location);
ASTNode* newField(SA::Type *type, ASTNode* defaultField, const std::string& name, SA::Location loc);
ASTNode* newClass(const char* name, ASTNode* members, SA::Location loc);
ASTNode* newClassInit(const char* name, ASTNode* fields, SA::Location loc);
ASTNode* newNewExpr(const char* className, ASTNode* args, bool isMutable,
                    SA::Location loc);
ASTNode* newNewArrayExpr(const char* className, ASTNode* args, bool isMutable,
                         ASTNode *arraySize, SA::Location loc);
ASTNode* newNewPointerArrayExpr(const char *className, ASTNode *arraySize,
                                SA::Location loc);
ASTNode *newNewAggregate(const char *className, ASTNode *fields,
                         bool isMutable, SA::Location loc);
ASTNode *newDelete(ASTNode *operand, bool isArray, bool isPointerArray,
                   SA::Location loc);
ASTNode* newMember(ASTNode* target, const char* name, SA::Location loc);
ASTNode* newStaticMember(const char *className, const char *name, SA::Location loc);
ASTNode* newAccessLabel(AccessLevel access, SA::Location loc);
void setFnModifiers(ASTNode *fn, bool isStatic, AccessLevel access,
                    bool hasExplicitAccess);
void markClassMethod(ASTNode *fn, const char *className);
ASTNode* newEnum(ASTNode* name, ASTNode* enumArgs, SA::Location loc, bool isClass = false, ASTNode* classNode = nullptr);
ASTNode* newEnumIdent(ASTNode* name, ASTNode* value, SA::Location loc);
ASTNode* newEnumClassIdent(ASTNode* name, ASTNode* args, SA::Location loc);

void ast_free(ASTNode *n);
ASTNode *ast_alloc(void);
SA::Type* make_type(DataTypes base, SA::Type* inner);
