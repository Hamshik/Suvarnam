#pragma once
#include "enums.h"
#include "structs.h"
#include <string>
#include <variant>
#include "HIRNodeStructs.hpp"


using HIRPayload = std::variant<
    std::monostate,
    HIRBlock *,
    std::string *,
    SA::Value *,
    HIRAssign *,
    HIRBinary *,
    HIRRange *,
    HIRIf *,
    HIRWhile *,
    HIRCall *,
    HIRElement *,
    HIRIndex *,
    HIRFn *,
    HIRRet *,
    HIRClassInit *,
    HIRStructDec *,
    HIRMemberAccess *
>;

class HIRNode {
public:
    ASTKind kind;
    SA::Type *type = nullptr; // Every mid-end node is strictly typed
    SA::Location loc{};
    bool isglobal = false;
    bool isDynamic = false;
    bool isMutable = false;
    bool hasMutableInfo = false;
    bool isSlice = false;

    HIRPayload data{std::monostate{}};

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

    explicit HIRNode(ASTKind k) : kind(k) {}
    template <typename T> HIRNode(ASTKind k, T *payload) : kind(k), data(payload) {}
};

inline HIRNode *makeHIRNode(SA::Arena &arena, ASTKind kind) {
    switch (kind) {
    case AST_BLOCK: return arena.makeAdjacent<HIRNode, HIRBlock>(kind).first;
    case AST_VAR:
    case AST_IMPORT:
    case AST_FUNCTION_REF: return arena.makeAdjacent<HIRNode, std::string>(kind).first;
    case AST_NUM:
    case AST_STR:
    case AST_CHAR:
    case AST_BOOL: return arena.makeAdjacent<HIRNode, SA::Value>(kind).first;
    case AST_ASSIGN: return arena.makeAdjacent<HIRNode, HIRAssign>(kind).first;
    case AST_BINOP:
    case AST_UNOP: return arena.makeAdjacent<HIRNode, HIRBinary>(kind).first;
    case AST_RANGE: return arena.makeAdjacent<HIRNode, HIRRange>(kind).first;
    case AST_IF:
    case AST_TERNARY: return arena.makeAdjacent<HIRNode, HIRIf>(kind).first;
    case AST_WHILE: return arena.makeAdjacent<HIRNode, HIRWhile>(kind).first;
    case AST_CALL: return arena.makeAdjacent<HIRNode, HIRCall>(kind).first;
    case AST_LIST: return arena.makeAdjacent<HIRNode, HIRElement>(kind).first;
    case AST_INDEX:
    case AST_PTR_INDEX:
    case AST_PTR_SLOT_INDEX: return arena.makeAdjacent<HIRNode, HIRIndex>(kind).first;
    case AST_FN: return arena.makeAdjacent<HIRNode, HIRFn>(kind).first;
    case AST_RETURN: return arena.makeAdjacent<HIRNode, HIRRet>(kind).first;
    case AST_CLASS_INIT: return arena.makeAdjacent<HIRNode, HIRClassInit>(kind).first;
    case AST_CLASS: return arena.makeAdjacent<HIRNode, HIRStructDec>(kind).first;
    case AST_MEMBER: return arena.makeAdjacent<HIRNode, HIRMemberAccess>(kind).first;
    default: return arena.make<HIRNode>(kind);
    }
}
