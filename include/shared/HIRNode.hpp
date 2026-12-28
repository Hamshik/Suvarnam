#pragma once
#include "enums.h"
#include "structs.h"
#include <string>
#include <variant>
#include "HIRNodeStructs.hpp"


using HIRPayload = std::variant<
    std::monostate,
    HIRBlock,
    std::string,     // variable names, function refs, import paths
    SA::Value,       // literals (AST_NUM, AST_STR, AST_CHAR, AST_BOOL)
    HIRAssign,
    HIRBinary,       // AST_BINOP, AST_UNOP
    HIRRange,
    HIRIf,           // AST_IF, AST_TERNARY
    HIRWhile,
    HIRCall,
    HIRElement,
    HIRIndex,        // AST_INDEX, AST_PTR_INDEX, AST_PTR_SLOT_INDEX
    HIRFn,
    HIRRet,
    HIRClassInit,
    HIRStructDec,
    HIRMemberAccess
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

    HIRPayload data;

    template <typename T>
    T &as() { return std::get<T>(data); }

    template <typename T>
    const T &as() const { return std::get<T>(data); }

    template <typename T>
    T *tryAs() { return std::get_if<T>(&data); }

    template <typename T>
    const T *tryAs() const { return std::get_if<T>(&data); }

    static HIRPayload defaultPayload(ASTKind k) {
        switch (k) {
        case AST_BLOCK:
            return HIRBlock{};
        case AST_VAR:
        case AST_IMPORT:
        case AST_FUNCTION_REF:
            return std::string{};
        case AST_NUM:
        case AST_STR:
        case AST_CHAR:
        case AST_BOOL:
            return SA::Value{};
        case AST_ASSIGN:
            return HIRAssign{};
        case AST_BINOP:
        case AST_UNOP:
            return HIRBinary{};
        case AST_RANGE:
            return HIRRange{};
        case AST_IF:
        case AST_TERNARY:
            return HIRIf{};
        case AST_WHILE:
            return HIRWhile{};
        case AST_CALL:
            return HIRCall{};
        case AST_LIST:
            return HIRElement{};
        case AST_INDEX:
        case AST_PTR_INDEX:
        case AST_PTR_SLOT_INDEX:
            return HIRIndex{};
        case AST_FN:
            return HIRFn{};
        case AST_RETURN:
            return HIRRet{};
        case AST_CLASS_INIT:
            return HIRClassInit{};
        case AST_CLASS:
            return HIRStructDec{};
        case AST_MEMBER:
            return HIRMemberAccess{};
        default:
            return std::monostate{};
        }
    }

    explicit HIRNode(ASTKind k) : kind(k), data(defaultPayload(k)) {}
};
