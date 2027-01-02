#pragma once
#include "structs.h"
#include "nodeStructs.hpp"
#include <string>
#include <variant>
#include "nodeStructs.hpp"

using ASTPayload = std::variant<
    std::monostate,
    std::string *,
    ASTLiteral *,
    ASTBinop *,
    ASTUnop *,
    ASTAssign *,
    ASTBlock *,
    ASTIf *,
    ASTTernary *,
    ASTWhile *,
    ASTFor *,
    ASTFnDef *,
    ASTCall *,
    ASTRet *,
    ASTList *,
    ASTRange *,
    ASTIndex *,
    ASTField *,
    ASTClassDecl *,
    ASTClassInit *,
    ASTNewExpr *,
    ASTDeleteExpr *,
    ASTMember *,
    ASTStaticMember *,
    ASTAccessLabel *,
    ASTEnum *
>;

struct ASTNode {
  SA::Location loc{};
  SA::Type *type = nullptr;
  ASTPayload data{std::monostate{}};
  ASTKind kind = AST_NULL;
  bool isglobal = false;
  bool is_variadic = false;
  bool isDynamic = false;
  bool isComparisonChain = false;
  bool ismut = false;

  template <typename T>
  T &as() { return *std::get<T *>(data); }

  template <typename T>
  const T &as() const { return *std::get<T *>(data); }

  template <typename T>
  T *tryAs() {
    auto value = std::get_if<T *>(&data);
    return value ? *value : nullptr;
  }

  template <typename T>
  const T *tryAs() const {
    auto value = std::get_if<T *>(&data);
    return value ? *value : nullptr;
  }

  ASTNode() = default;
  explicit ASTNode(ASTKind k) : kind(k), data(std::monostate{}) {}
  template <typename T> ASTNode(ASTKind k, T *payload) : kind(k), data(payload) {}
};

inline ASTNode *makeASTNode(SA::Arena &arena, ASTKind kind) {
  switch (kind) {
  case AST_VAR:
  case AST_IMPORT:
    return arena.makeAdjacent<ASTNode, std::string>(kind).first;
  case AST_NUM:
  case AST_STR:
  case AST_CHAR:
  case AST_BOOL:
    return arena.makeAdjacent<ASTNode, ASTLiteral>(kind).first;
  case AST_BINOP:
    return arena.makeAdjacent<ASTNode, ASTBinop>(kind).first;
  case AST_UNOP:
    return arena.makeAdjacent<ASTNode, ASTUnop>(kind).first;
  case AST_ASSIGN:
  case AST_ENUM_IDENT:
    return arena.makeAdjacent<ASTNode, ASTAssign>(kind).first;
  case AST_BLOCK:
  case AST_DECL:
    return arena.makeAdjacent<ASTNode, ASTBlock>(kind).first;
  case AST_IF:
    return arena.makeAdjacent<ASTNode, ASTIf>(kind).first;
  case AST_TERNARY:
    return arena.makeAdjacent<ASTNode, ASTTernary>(kind).first;
  case AST_WHILE:
    return arena.makeAdjacent<ASTNode, ASTWhile>(kind).first;
  case AST_FOR:
    return arena.makeAdjacent<ASTNode, ASTFor>(kind).first;
  case AST_FN:
  {
    auto [node, payload] = arena.makeAdjacent<ASTNode, ASTFnDef>(kind);
    payload->otherInfo = arena.make<ColdFNdef>();
    return node;
  }
  case AST_CALL:
  case AST_ENUM_WITH_ARGS_IDENT:
  {
    auto [node, payload] = arena.makeAdjacent<ASTNode, ASTCall>(kind);
    payload->otherInfo = arena.make<ColdCall>();
    return node;
  }
  case AST_RETURN:
    return arena.makeAdjacent<ASTNode, ASTRet>(kind).first;
  case AST_LIST:
    return arena.makeAdjacent<ASTNode, ASTList>(kind).first;
  case AST_RANGE:
    return arena.makeAdjacent<ASTNode, ASTRange>(kind).first;
  case AST_INDEX:
  case AST_PTR_INDEX:
  case AST_PTR_SLOT_INDEX:
    return arena.makeAdjacent<ASTNode, ASTIndex>(kind).first;
  case AST_FIELD:
    return arena.makeAdjacent<ASTNode, ASTField>(kind).first;
  case AST_CLASS:
    return arena.makeAdjacent<ASTNode, ASTClassDecl>(kind).first;
  case AST_CLASS_INIT:
    return arena.makeAdjacent<ASTNode, ASTClassInit>(kind).first;
  case AST_NEW:
    return arena.makeAdjacent<ASTNode, ASTNewExpr>(kind).first;
  case AST_DELETE:
    return arena.makeAdjacent<ASTNode, ASTDeleteExpr>(kind).first;
  case AST_MEMBER:
    return arena.makeAdjacent<ASTNode, ASTMember>(kind).first;
  case AST_STATIC_MEMBER:
    return arena.makeAdjacent<ASTNode, ASTStaticMember>(kind).first;
  case AST_ACCESS_LABEL:
    return arena.makeAdjacent<ASTNode, ASTAccessLabel>(kind).first;
  case AST_ENUM:
    return arena.makeAdjacent<ASTNode, ASTEnum>(kind).first;
  default:
    return arena.make<ASTNode>(kind);
  }
}

inline ASTNode *makeASTNode(ASTKind kind) {
  return makeASTNode(SA::currentArena(), kind);
}
