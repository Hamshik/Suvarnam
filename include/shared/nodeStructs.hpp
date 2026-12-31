#pragma once
#include "shared/enums.h"
#include <cstddef>
#include <string>
#include <vector>

namespace SA {
struct Param;
struct idxExpr;
} // namespace SA

struct ASTNode;

struct ASTLiteral {
  std::string raw; // e.g. "123", "3.14", "true", "hello"
  size_t len = 0;
};

struct ASTBinop {
  OP_kind_t op = OP_ADD;
  ASTNode *left = nullptr;
  ASTNode *right = nullptr;
};

struct ASTUnop {
  OP_kind_t op = OP_POS;
  ASTNode *operand = nullptr;
};

struct ASTAssign {
  ASTNode *lhs = nullptr;
  ASTNode *rhs = nullptr;
  bool isDec = false;
  OP_kind_t op = OP_ASSIGN;
};

struct ASTBlock {
  std::vector<ASTNode *> *stmts = nullptr;
};

struct ASTIf {
  ASTNode *cond = nullptr;
  ASTNode *thenBranch = nullptr;
  ASTNode *elseBranch = nullptr;
};

struct ASTTernary {
  ASTNode *cond = nullptr;
  ASTNode *thenExpr = nullptr;
  ASTNode *elseExpr = nullptr;
};

struct ASTWhile {
  ASTNode *cond = nullptr;
  ASTNode *body = nullptr;
  ASTNode *expr = nullptr;
};

struct ASTFor {
  std::string iterator_var_name;
  ASTNode *iterable = nullptr;
  ASTNode *body = nullptr;
  bool isVarMut = false;
};

struct ColdFNdef {
  std::string owner;
  std::string symbolName;
  std::string declaredClassName;
  bool isStatic, hasExplicitAccess = false;
  AccessLevel access = ACCESS_PUBLIC;
};

struct ASTFnDef {
  std::string name;
  std::vector<SA::Param> *params = nullptr;
  ASTNode *body = nullptr;
  ColdFNdef* otherInfo = new ColdFNdef;
};

struct ColdCall {
  std::string resolvedName;
  std::string staticOwner;
  ASTNode *receiver = nullptr;
};

struct ASTCall {
  std::string name;
  std::vector<ASTNode *> *args = nullptr;
  ColdCall* otherInfo = new ColdCall;
};

struct ASTRet {
  ASTNode *value = nullptr;
};

struct ASTList {
  std::vector<ASTNode *> *elements = nullptr;
  size_t count = 0;
};

struct ASTRange {
  ASTNode *start = nullptr;
  ASTNode *end = nullptr;
  ASTNode *step = nullptr;
  bool isexslusive = false;
};

struct ASTIndex {
  ASTNode *target = nullptr;  // The thing being indexed (e.g., 'list')
  SA::idxExpr *idx = nullptr; // The position (e.g., '0' or 'i+1')
  bool islhs = false;
};

struct ASTField {
  ASTNode *defaultField = nullptr;
  std::string name;
  bool isStatic = false;
  AccessLevel access = ACCESS_PRIVATE;
  bool hasExplicitAccess = false;
};

struct ASTClassDecl {
  std::string name;
  std::vector<ASTNode *> *fields = nullptr;
  std::vector<ASTNode *> *methods = nullptr;
  std::vector<ASTNode *> *staticFields = nullptr;
};

struct ASTClassInit {
  std::string name;
  std::vector<ASTNode *> *fields = nullptr;
};

struct ASTNewExpr {
  std::string className;
  std::vector<ASTNode *> *args = nullptr;
  std::vector<ASTNode *> *fields = nullptr;
  ASTNode *arraySize = nullptr;
  bool isMutable = false;
  bool isAggregate = false;
  bool isArray = false;
  bool isPointerArray = false;
};

struct ASTDeleteExpr {
  ASTNode *operand = nullptr;
  bool isArray = false;
  bool isPointerArray = false;
  bool isStackPtrList = false;
};

struct ASTMember {
  ASTNode *target = nullptr;
  std::string name;
  size_t index = 0;
  bool is_mutable = false;
  bool is_static = false;
};

struct ASTStaticMember {
  std::string className;
  std::string name;
  bool is_mutable = false;
};

struct ASTAccessLabel {
  AccessLevel access = ACCESS_PUBLIC;
};

struct ASTEnum {
  ASTNode *name = nullptr;
  ASTNode *classNode = nullptr;
  std::vector<ASTNode *> *fields = nullptr;
  bool isClass = false;
};