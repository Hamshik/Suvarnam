#pragma once
#include "shared/enums.h"
#include <cstddef>
#include <string>
#include <vector>

namespace SA {
struct Param;
struct idxExpr;
struct Type;
struct Location;
} // namespace SA

struct ASTNode;

struct ColdFNdef {
  std::string owner;
  std::string symbolName;
  std::string declaredClassName;
  AccessLevel access = ACCESS_PUBLIC;
  bool isStatic = false;
  bool hasExplicitAccess = false;
};

struct ColdCall {
  std::string resolvedName;
  std::string staticOwner;
  ASTNode *receiver = nullptr;
};

struct ASTLiteral {
  std::string raw;
  size_t len = 0;
};

struct ASTBinop {
  ASTNode *left = nullptr;
  ASTNode *right = nullptr;
  OP_kind_t op = OP_ADD;
};

struct ASTUnop {
  ASTNode *operand = nullptr;
  OP_kind_t op = OP_POS;
};

struct ASTAssign {
  ASTNode *lhs = nullptr;
  ASTNode *rhs = nullptr;
  OP_kind_t op = OP_ASSIGN;
  bool isDec = false;
};

struct ASTBlock {
  std::vector<ASTNode *> stmts;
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

struct ASTFnDef {
  std::string name;
  std::vector<SA::Param> params;
  ASTNode *body = nullptr;
  ColdFNdef *otherInfo = nullptr; // prefer unique_ptr / lazy init over raw new
};

struct ASTCall {
  std::string name;
  std::vector<ASTNode *> args;
  ColdCall *otherInfo = nullptr;  // prefer unique_ptr / lazy init over raw new
};

struct ASTRet {
  ASTNode *value = nullptr;
};

struct ASTList {
  std::vector<ASTNode *> elements;
  size_t count = 0;
};

struct ASTRange {
  ASTNode *start = nullptr;
  ASTNode *end = nullptr;
  ASTNode *step = nullptr;
  bool isexslusive = false;
};

struct ASTIndex {
  ASTNode *target = nullptr;
  SA::idxExpr *idx = nullptr;
  bool islhs = false;
};

struct ASTField {
  std::string name;
  ASTNode *defaultField = nullptr;
  AccessLevel access = ACCESS_PRIVATE;
  bool isStatic = false;
  bool hasExplicitAccess = false;
};

struct ASTClassDecl {
  std::string name;
  std::vector<ASTNode *> fields;
  std::vector<ASTNode *> methods;
  std::vector<ASTNode *> staticFields;
};

struct ASTClassInit {
  std::string name;
  std::vector<ASTNode *> fields;
};

struct ASTNewExpr {
  std::string className;
  std::vector<ASTNode *> args;
  std::vector<ASTNode *> fields;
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
  std::string name;
  ASTNode *target = nullptr;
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
  std::vector<ASTNode *> fields;
  bool isClass = false;
};