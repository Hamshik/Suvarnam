#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "SymbolTable/BuiltinRegistry.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include "frontend/ast/ast.h"
#include "utils/error_handler/error.h"

#include <cstring>
#include <string>
#include <vector>

SA::Type* Semantic::call(ASTNode *n) {
  if (!n || !n->call.name) return nullptr;

  if (n->call.receiver && n->call.receiver->kind == AST_VAR &&
      n->call.receiver->var) {
    const std::string receiverName = n->call.receiver->var;
    const bool staticSelf =
        currFnStatic && !currClass.empty() && receiverName == "self" &&
        !ctx->sym.findSym("self");
    const bool classReceiver =
        ctx->sym.structExists(receiverName) == SUCCESS &&
        !ctx->sym.findSym(receiverName.c_str());
    if (staticSelf || classReceiver) {
      const std::string owner = staticSelf ? currClass : receiverName;
      const std::string methodName = owner + "::" + n->call.name;
      FnSymbol *method = ctx->sym.fnFind(methodName.c_str());
      if (method) {
        if (!method->node_ptr || !method->node_ptr->fn_def.isStatic) {
          panic(n->loc, SEM_OTHER_ERROR,
                "Instance methods require an object receiver");
          return nullptr;
        }
        n->call.staticOwner = strdup(owner.c_str());
        ast_free(n->call.receiver);
        n->call.receiver = nullptr;
      }
    }
  }

  std::string lookupName = n->call.name;
  if (n->call.staticOwner) {
    lookupName = std::string(n->call.staticOwner) + "::" + n->call.name;
    if (!n->call.resolvedName)
      n->call.resolvedName = strdup(lookupName.c_str());
  }
  if (!n->call.receiver && !currClass.empty()) {
    const std::string classMethodName = currClass + "::" + n->call.name;
    FnSymbol *method = ctx->sym.fnFind(classMethodName.c_str());
    if (method) {
      lookupName = classMethodName;
      if (!n->call.resolvedName)
        n->call.resolvedName = strdup(lookupName.c_str());
      if (method->node_ptr && !method->node_ptr->fn_def.isStatic)
        n->call.receiver = newVar("self", UNKNOWN, n->loc);
    }
  }
  if (n->call.receiver) {
    SA::Type *receiverType = checkExpr(n->call.receiver);
    if (!receiverType || receiverType->isPoisonTy())
      return receiverType;
    if (receiverType->kind != SA::USER_DEFINED || !receiverType->objType) {
      panic(n->loc, SEM_OTHER_ERROR,
            "Method calls require an instance of a class");
      return nullptr;
    }
    lookupName = *receiverType->objType + "::" + n->call.name;
    FnSymbol *method = ctx->sym.fnFind(lookupName.c_str());
    if (method && method->node_ptr->fn_def.isStatic) {
      warn(n->loc, (warnc_t)SEM_OTHER_ERROR,
            "Static methods must be called with Class::method");
    }
    if (!n->call.resolvedName)
      n->call.resolvedName = strdup(lookupName.c_str());
  }

  // Special handling for built-in 'len' property
  if (!n->call.receiver && strcmp(n->call.name, "len") == 0) {
    SA::Type* arg_type = checkExpr(n->call.args);
    if (!arg_type || arg_type->base != LIST) {
      panic( n->loc, SEM_INDEX_NOT_ARRAY, "len() expects a list argument");
      return nullptr;
    }
    // Return I32 for the length
    n->type = new SA::Type(I32, nullptr);
    return n->type;
  }

  ResolvedSig sig = getCallSig(lookupName.c_str());
  FnSymbol *f = ctx->sym.fnFind(lookupName.c_str());
  if (f && f->node_ptr && f->node_ptr->fn_def.owner) {
    const auto &method = f->node_ptr->fn_def;
    if (n->call.staticOwner && !method.isStatic) {
      panic(n->loc, SEM_OTHER_ERROR,
            logfMsg("Instance method '%s' reqiures instance of object '%s'", n->call.name, n->call.staticOwner));
      return nullptr;
    }
    if (method.access != ACCESS_PUBLIC && currClass != method.owner) {
      panic(n->loc, SEM_OTHER_ERROR, "Method is not accessible here");
      return nullptr;
    }
  }
  const int parameterOffset =
      n->call.receiver && f && f->node_ptr && f->node_ptr->fn_def.owner &&
              !f->node_ptr->fn_def.isStatic
          ? 1 : 0;
  sig.paramCount -= parameterOffset;
  
  if (!sig.exists) {
    panic( n->loc, SEM_CALL_UNDEF_FN, n->call.name);
    return nullptr; // Return early to avoid redundant errors like ARGC_MISMATCH
  }

  // count args and check types (args are stored as a left-associated AST_SEQ list)
  int argc = 0;
  for (ASTNode *it = n->call.args; it != NULL;) {
    argc++;
    if (it->kind == AST_SEQ)
      it = it->seq.b;
    else
      it = NULL;
  }

  BuiltinFunction* b = n->call.receiver
                           ? nullptr
                           : BuiltinRegistry::instance().lookup(n->call.name);

  bool isVariadicBuiltin = false;
  bool has_variadic_user_param = false;
  size_t fixed_user_param_count = 0;
  if (b) {
    for (auto *param : b->param_types) {
      if (param && param->type->base == UNKNOWN) {
        isVariadicBuiltin = true;
        break;
      }
    }
  }
  if (f) {
    for (int i = parameterOffset; i < f->paramCount; ++i) {
      if (f->params[i].is_variadic) {
        has_variadic_user_param = true;
        break;
      }
      ++fixed_user_param_count;
    }
  }

  if (!isVariadicBuiltin && !has_variadic_user_param) {
    // Non-variadic: exact arg count must match signature
    if (argc != (int)sig.paramCount) {
      panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
      return nullptr;
    }

    // Simple one-to-one checking
    ASTNode *arg = n->call.args;
    for (int i = 0; i < sig.paramCount; ++i) {
      ASTNode *cur = arg ? (arg->kind == AST_SEQ ? arg->seq.a : arg) : NULL;
      SA::Type *want = nullptr;
      if (f && i + parameterOffset < f->paramCount) {
        want = f->params[i + parameterOffset].type;
      } else if (b && i < (int)b->param_types.size()) {
        want = b->param_types[i]->type;
      }

      if (want && want->base != UNKNOWN && isNumeric(want->base))
        forceNumericType(cur, want->base);

      SA::Type *at = checkExpr(cur, want);
      if (!at) return nullptr;
      if (at && want && want->base != UNKNOWN &&
          !typesAreCompatible(at, want)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return nullptr;
      }

      if (arg && arg->kind == AST_SEQ)
        arg = arg->seq.b;
      else
        arg = NULL;
    }
  } else if (isVariadicBuiltin) {
    // builtin variadic: compute fixed param count (parameters before UNKNOWN)
    int fixed_param_count = 0;
    if (b) {
      for (auto *pt : b->param_types) {
        if (!pt || pt->type->base == UNKNOWN) break;
        ++fixed_param_count;
      }
    }

    // check up to fixed params
    ASTNode *arg = n->call.args;
    for (int i = 0; i < fixed_param_count; ++i) {
      ASTNode *cur = arg ? (arg->kind == AST_SEQ ? arg->seq.a : arg) : NULL;
      SA::Type *want = (b && i < (int)b->param_types.size()) ? b->param_types[i]->type : nullptr;
      if (want && want->base != UNKNOWN && isNumeric(want->base))
        forceNumericType(cur, want->base);
      SA::Type *at = nullptr;
      SA::Type *want_ref = want;
      at = checkExpr(cur, want_ref);
      if (!at) return nullptr;
      if (at && want && want->base != UNKNOWN &&
          !typesAreCompatible(at, want)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return nullptr;
      }
      if (arg && arg->kind == AST_SEQ)
        arg = arg->seq.b;
      else
        arg = NULL;
    }

    // Remaining args: check against last builtin param type if present
    SA::Type *last_want = b && !b->param_types.empty() ? b->param_types.back()->type : nullptr;
    while (arg) {
      ASTNode *cur = (arg->kind == AST_SEQ ? arg->seq.a : arg);
      if (last_want && last_want->base != UNKNOWN && isNumeric(last_want->base))
        forceNumericType(cur, last_want->base);
      SA::Type *at = nullptr;
      SA::Type *want_ref = last_want;
      at = checkExpr(cur, want_ref);
      if (!at) return nullptr;
      if (at && last_want && last_want->base != UNKNOWN &&
          !typesAreCompatible(at, last_want)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return nullptr;
      }
      if (arg->kind == AST_SEQ)
        arg = arg->seq.b;
      else
        arg = NULL;
    }
  } else /* has_variadic_user_param */ {
    // Build variadic inner type list
    std::vector<SA::Type *> variadic_inner_types;
    for (int i = fixed_user_param_count + parameterOffset;
         i < f->paramCount; ++i) {
      if (f->params[i].is_variadic) {
        SA::Type *inner = f->params[i].type ? f->params[i].type->inner : nullptr;
        variadic_inner_types.push_back(inner);
      }
    }

    if (argc < (int)fixed_user_param_count) {
      panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
      return nullptr;
    }

    ASTNode *arg = n->call.args;
    int idx = 0; // argument index
    // First, check fixed parameters
    for (int i = 0; i < (int)fixed_user_param_count; ++i, ++idx) {
      ASTNode *cur = arg ? (arg->kind == AST_SEQ ? arg->seq.a : arg) : NULL;
      SA::Type *want = f && i + parameterOffset < f->paramCount
                           ? f->params[i + parameterOffset].type
                           : nullptr;
      if (want && want->base != UNKNOWN && isNumeric(want->base))
        forceNumericType(cur, want->base);
      SA::Type *at = checkExpr(cur, want);
      if (!at) return nullptr;
      if (at && want && want->base != UNKNOWN &&
          !typesAreCompatible(at, want)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return nullptr;
      }
      if (arg && arg->kind == AST_SEQ)
        arg = arg->seq.b;
      else
        arg = NULL;
    }

    // Now distribute remaining args into variadic groups
    size_t current_group = 0;
    std::vector<bool> group_has_arg(variadic_inner_types.size(), false);
    auto type_matches = [](SA::Type *expected, SA::Type *actual) {
      if (!expected) return true;
      if (!actual) return false;
      return expected->base == ANY || expected->base == actual->base;
    };

    while (arg) {
      ASTNode *cur = (arg->kind == AST_SEQ ? arg->seq.a : arg);
      SA::Type *actual_hint = nullptr;
      // Try to infer actual type by checking without hint first
      SA::Type *at = nullptr;
      SA::Type *tmp_want = nullptr;
      at = checkExpr(cur, tmp_want);
      if (!at) return nullptr;
      // Find matching variadic group starting from current_group
      size_t g = current_group;
      for (; g < variadic_inner_types.size(); ++g) {
        if (type_matches(variadic_inner_types[g], at)) break;
      }
      if (g >= variadic_inner_types.size()) g = variadic_inner_types.size() - 1; // default last

      // Now validate the argument against the chosen group's inner type
      SA::Type *want = variadic_inner_types[g];
      if (want && want->base != UNKNOWN && isNumeric(want->base))
        forceNumericType(cur, want->base);
      SA::Type *at2 = checkExpr(cur, want);
      if (!at2) return nullptr;
      if (at2 && want && want->base != UNKNOWN && want->base != ANY &&
          !typesAreCompatible(at2, want)) {
        panic(n->loc, SEM_ARG_TYPE_MISMATCH, n->call.name);
        return nullptr;
      }

      group_has_arg[g] = true;

      // advance
      if (arg->kind == AST_SEQ)
        arg = arg->seq.b;
      else
        arg = NULL;
      ++idx;
      current_group = g; // Continue from this group
    }

    if (variadic_inner_types.size() > 1) {
      for (size_t i = 0; i < group_has_arg.size(); ++i) {
        if (!group_has_arg[i]) {
          panic(n->loc, SEM_ARGC_MISMATCH, n->call.name);
          return nullptr;
        }
      }
    }
  }

  if (!sig.ret) {
      sig.ret = new SA::Type(UNKNOWN, NULL);
  }
  n->type = sig.ret;
  return sig.ret;
}
