#pragma once
#include "enums.h"
#include "structs.h"
#include <string>
#include <vector>

class HIRNode;

struct Fields {
  enum class NodePtrKind { AST, HIR };

  union NodePointer {
    ASTNode *astNode;
    HIRNode *hirNode;

    NodePointer() : astNode(nullptr) {}
  } nodePtr;

  NodePtrKind nodePtrKind = NodePtrKind::HIR;
  std::string name;
  size_t index = 0;
  bool isMut = false;
  bool isStatic = false;
  AccessLevel access = ACCESS_PUBLIC;
  SA::Type *type = nullptr;
};

struct HIRBlock {
  std::vector<HIRNode *> *stmts = nullptr;
};

struct HIRAssign {
  HIRNode *target = nullptr;
  HIRNode *value = nullptr;
  bool isDec = false;
};

struct HIRBinary {
  OP_kind_t op = OP_ADD;
  HIRNode *left = nullptr;
  HIRNode *right = nullptr; // nullptr for unary ops
};

struct HIRRange {
  HIRNode *start = nullptr;
  HIRNode *end = nullptr;
  HIRNode *step = nullptr;
};

struct HIRIf {
  HIRNode *cond = nullptr;
  HIRNode *thenBranch = nullptr;
  HIRNode *elseBranch = nullptr;
};

struct HIRWhile {
  HIRNode *cond = nullptr;
  HIRNode *body = nullptr;
  HIRNode *expr = nullptr;
};

struct HIRCall {
  std::string targetFb;
  std::vector<HIRNode *> *args = nullptr;
  std::string initFunction;
  SA::Type *initElementType = nullptr;
  bool initAggregate = false;
};

struct HIRElement {
  std::vector<HIRNode *> *elements = nullptr;
};

struct HIRIndex {
  HIRNode *target = nullptr;
  std::vector<HIRNode *> *idx = nullptr;
  bool islhs = false;
};

struct HIRFn {
  std::vector<HIRNode *> *body = nullptr;
  std::vector<SA::Param *> *params = nullptr;
  size_t paramCount = 0;
  std::string name;
  bool isInternal = false;
};

struct HIRRet {
  HIRNode *value = nullptr;
};

struct HIRClassInit {
  std::string name;
  std::vector<Fields *> *fields = nullptr;
};

struct HIRStructDec {
  std::string name;
  std::vector<Fields *> *fields = nullptr;
};

struct HIRMemberAccess {
  HIRNode *target = nullptr;
  size_t index = 0;
  std::string name;
};