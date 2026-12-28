#pragma once
#include "structs.h"
#include "nodeStructs.hpp"
#include <string>
#include <variant>
#include "nodeStructs.hpp"

using ASTPayload = std::variant<
    std::monostate,
    std::string,     // AST_VAR, AST_IMPORT
    ASTLiteral,      // AST_NUM, AST_STR, AST_CHAR, AST_BOOL
    ASTBinop,
    ASTUnop,
    ASTAssign,       // AST_ASSIGN, AST_ENUM_IDENT
    ASTBlock,
    ASTIf,
    ASTTernary,
    ASTWhile,
    ASTFor,
    ASTFnDef,
    ASTCall,         // AST_CALL, AST_ENUM_WITH_ARGS_IDENT
    ASTRet,
    ASTList,
    ASTRange,
    ASTIndex,
    ASTField,
    ASTClassDecl,
    ASTClassInit,
    ASTNewExpr,
    ASTDeleteExpr,
    ASTMember,
    ASTStaticMember,
    ASTAccessLabel,
    ASTEnum
>;

struct ASTNode {
  ASTKind kind = AST_NULL;

  SA::Type *type = nullptr;
  bool isglobal = false;
  bool is_variadic = false;
  bool isDynamic = false;
  bool isComparisonChain = false;

  bool ismut = false;
  SA::Location loc{};

  ASTPayload data;

  template <typename T>
  T &as() { return std::get<T>(data); }

  template <typename T>
  const T &as() const { return std::get<T>(data); }

  template <typename T>
  T *tryAs() { return std::get_if<T>(&data); }

  template <typename T>
  const T *tryAs() const { return std::get_if<T>(&data); }

  static ASTPayload defaultPayload(ASTKind k) {
    switch (k) {
    case AST_VAR:
    case AST_IMPORT:
      return std::string{};
    case AST_NUM:
    case AST_STR:
    case AST_CHAR:
    case AST_BOOL:
      return ASTLiteral{};
    case AST_BINOP:
      return ASTBinop{};
    case AST_UNOP:
      return ASTUnop{};
    case AST_ASSIGN:
    case AST_ENUM_IDENT:
      return ASTAssign{};
    case AST_BLOCK:
      return ASTBlock{};
    case AST_IF:
      return ASTIf{};
    case AST_TERNARY:
      return ASTTernary{};
    case AST_WHILE:
      return ASTWhile{};
    case AST_FOR:
      return ASTFor{};
    case AST_FN:
      return ASTFnDef{};
    case AST_CALL:
    case AST_ENUM_WITH_ARGS_IDENT:
      return ASTCall{};
    case AST_RETURN:
      return ASTRet{};
    case AST_LIST:
      return ASTList{};
    case AST_RANGE:
      return ASTRange{};
    case AST_INDEX:
      return ASTIndex{};
    case AST_FIELD:
      return ASTField{};
    case AST_CLASS:
      return ASTClassDecl{};
    case AST_CLASS_INIT:
      return ASTClassInit{};
    case AST_NEW:
      return ASTNewExpr{};
    case AST_DELETE:
      return ASTDeleteExpr{};
    case AST_MEMBER:
      return ASTMember{};
    case AST_STATIC_MEMBER:
      return ASTStaticMember{};
    case AST_ACCESS_LABEL:
      return ASTAccessLabel{};
    case AST_ENUM:
      return ASTEnum{};
    default:
      return std::monostate{};
    }
  }

  ASTNode() = default;
  explicit ASTNode(ASTKind k) : kind(k), data(defaultPayload(k)) {}
};
