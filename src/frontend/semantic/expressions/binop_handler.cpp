
#include "shared/enums.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"
#include "semantic/semantic.hpp"
#include <cstddef>

SA::Type* Semantic::binop(ASTNode *n, SA::Type* type) {
  auto &bin = n->as<ASTBinop>();
  // Use &type to allow inference to flow into children
  SA::Type* lt = checkExpr(bin.left, type);
  SA::Type* rt = checkExpr(bin.right, type);
  if (!lt || !rt || lt->isPoisonTy() || rt->isPoisonTy()) {
    n->type = SA::Type::poison();
    return n->type;
  }

  // 1. Numeric Literal Inference (Improved)
  if (bin.left->kind == AST_NUM && (!bin.left->type || bin.left->type->base == UNKNOWN)) {
      if (isNumeric(rt->base)) { bin.left->type = rt; lt = rt; }
  }
  else if (bin.right->kind == AST_NUM && bin.right->type->base == UNKNOWN) {
      if (isNumeric(lt->base)) { bin.right->type = lt; rt = lt; }
  }

  const bool isComparison =
      bin.op == OP_EQ || bin.op == OP_NEQ || bin.op == OP_LT ||
      bin.op == OP_LE || bin.op == OP_GT || bin.op == OP_GE;

  // 2. Disallow Pointer Arithmetic except pointer comparisons
  if (lt->base == PTR || rt->base == PTR) {
    if (!isComparison) {
      panic(n->loc, SEM_NUMOP_NEEDS_NUM, "pointer arithmetic not supported");
      n->type = SA::Type::poison();
      return n->type;
    }
    const bool bothPtrs = lt->base == PTR && rt->base == PTR;
    const bool hasNull =
        bin.left->kind == AST_NULL || bin.right->kind == AST_NULL;
    if (!bothPtrs || (!hasNull && !typesAreEqual(lt, rt))) {
      panic(n->loc, SEM_OTHER_ERROR,
            "pointer comparison requires matching pointer types or null");
      n->type = SA::Type::poison();
      return n->type;
    }
    n->type = SA::currentArena().make<SA::Type>(BOOL, nullptr);
    return n->type;
  }

  // 3. String Concatenation & multiplication
  if (lt->base == STRINGS || rt->base == STRINGS) {

    bool is_valid_mul = (bin.op == OP_MUL) &&
                        ((lt->base == STRINGS && isNumeric(rt->base)) ||
                         (isNumeric(lt->base) && rt->base == STRINGS));
    bool is_valid_add = (bin.op == OP_ADD) && (lt->base == STRINGS && rt->base == STRINGS);

    if (!is_valid_mul && !is_valid_add) {
      panic(n->loc, SEM_OTHER_ERROR, "invalid string operation");
      n->type = SA::Type::poison();
      return n->type;
    }

    // Re-use a global type pointer if possible to save memory
    n->type = SA::currentArena().make<SA::Type>(STRINGS, nullptr);
    return n->type;
  }

  // 4. Comparison Operators
  switch (bin.op) {
    case OP_LT: case OP_LE: case OP_GT: case OP_GE:
    case OP_EQ: case OP_NEQ:
      if (!isNumeric(lt->base) || !isNumeric(rt->base)) {
          // If they aren't numeric, allow EQ/NEQ only if they are the exact same type
          if ((bin.op == OP_EQ || bin.op == OP_NEQ) && typesAreEqual(lt, rt)) {
              // Valid (e.g., comparing two lists or strings)
          } else {
              panic(n->loc, SEM_OTHER_ERROR,
                    "comparison requires numeric operands or matching types");
              n->type = SA::Type::poison();
              return n->type;
          }
      }
      n->type = SA::currentArena().make<SA::Type>(BOOL, nullptr);
      return n->type;

    case OP_AND: case OP_OR:
      if (lt->base != BOOL || rt->base != BOOL) {
        panic(n->loc, SEM_OTHER_ERROR,
              "logical operators require boolean operands");
        n->type = SA::Type::poison();
        return n->type;
      }
      n->type = SA::currentArena().make<SA::Type>(BOOL, nullptr);
      return n->type;

    default:
      // 5. Arithmetic & Bitwise
      if (!isNumeric(lt->base) || !isNumeric(rt->base)) {
        panic(n->loc, SEM_NUMOP_NEEDS_NUM);
        n->type = SA::Type::poison();
        return n->type;
      }

      if (bin.op == OP_LSHIFT || bin.op == OP_RSHIFT ||
          bin.op == OP_BITAND || bin.op == OP_BITOR || bin.op == OP_BITXOR) {
        if (!isInt(lt->base) || !isInt(rt->base)) {
          panic(n->loc, SEM_NUMOP_NEEDS_NUM, "bitwise ops require integer types");
          n->type = SA::Type::poison();
          return n->type;
        }
      }

      // Promote returns the dominant base type (e.g., f64 > i32)
      DataTypes promted_t = promote(lt->base, rt->base);
      n->type = n->type->base == promted_t ? n->type : SA::currentArena().make<SA::Type>(promted_t, nullptr);
      return n->type;
  }
}
