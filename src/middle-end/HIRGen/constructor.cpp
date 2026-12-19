#include "HIRGen/HIRGen.hpp"
#include "semantic/semantic.hpp"
#include "shared/HIRNode.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"
#include <cstring>

HIRNode *HIRGenerator::createLiteral(SA::Value value, SA::Type *type, ASTKind kind) {
  DataTypes base = type->base;

  HIRNode *node = new HIRNode(kind);

  node->val = value;
  node->type = type ? type : new SA::Type(base, nullptr);
  if (node->type && node->type->base == UNKNOWN)
    node->type->base = base;
  return node;
}

// Helper: Generate a Binary Operation
HIRNode *HIRGenerator::createBinOp(OP_kind_t op, HIRNode *left, HIRNode *right,
                           SA::Type *result_type) {
  HIRNode *node = new HIRNode(ASTKind::AST_BINOP);
  node->binary.op = op;
  node->binary.left = left;
  node->binary.right = right;
  node->type = result_type;
  return node;
}

HIRNode *HIRGenerator::cloneNode(const HIRNode *src) {
    if (!src)
        return nullptr;

    HIRNode *dst = new HIRNode(src->kind);

    dst->type = src->type;
    dst->loc = src->loc;
    dst->isglobal = src->isglobal;
    dst->isDynamic = src->isDynamic;
    dst->isMutable = src->isMutable;
    dst->hasMutableInfo = src->hasMutableInfo;

    switch (src->kind) {
        case AST_VAR:
        case AST_FUNCTION_REF:
            dst->name = strdup(src->name);
            break;

        case AST_UNOP:
            dst->binary.op = src->binary.op;
            dst->binary.left = cloneNode(src->binary.left);
            break;

        case AST_INDEX:
            dst->index.target = cloneNode(src->index.target);
            dst->index.idx = &*(src->index.idx);
            dst->index.islhs = src->index.islhs;
            break;

        case AST_MEMBER:
            dst->memberAccess.target = cloneNode(src->memberAccess.target);
            dst->memberAccess.index = src->memberAccess.index;
            dst->memberAccess.name = src->memberAccess.name;
            break;

        case AST_BINOP:
            dst->binary.op = src->binary.op;
            dst->binary.left = cloneNode(src->binary.left);
            dst->binary.right = cloneNode(src->binary.right);
            break;

        // Add other node kinds as needed.

        default:
            fprintf(stderr, "cloneNode: unsupported HIR kind %d\n", src->kind);
            abort();
    }

    return dst;
}

// Helper: Generate an Assignment
HIRNode *HIRGenerator::createAssign(HIRNode *target,
                                         HIRNode *value,
                                         OP_kind_t op,
                                         bool isDec) {
    HIRNode *node = new HIRNode(ASTKind::AST_ASSIGN);

    node->assign.target = target;
    node->assign.isDec = isDec;
  
  switch (op) {
    case OP_kind::OP_ASSIGN:
      node->assign.value = value;
      break;

    assignCases(OP_PLUS_ASSIGN, OP_ADD);
    assignCases(OP_MUL_ASSIGN, OP_MUL);
    assignCases(OP_DIV_ASSIGN, OP_DIV);
    assignCases(OP_MOD_ASSIGN, OP_MOD);
    assignCases(OP_LSHIFT_ASSIGN, OP_LSHIFT);
    assignCases(OP_RSHIFT_ASSIGN, OP_RSHIFT);
    assignCases(OP_MINUS_ASSIGN, OP_SUB);
    assignCases(OP_POW_ASSIGN, OP_POW);
    
    default: break;
  }
  node->type = target ? target->type : value->type;
  node->assign.isDec = isDec;
  return node;
}

// Helper: Generate a Universal Loop (While)
HIRNode *HIRGenerator::createWhileLoop(HIRNode *cond, HIRNode *body) {
  HIRNode *node = new HIRNode(ASTKind::AST_WHILE);
  node->whileLoop.cond = cond;
  node->whileLoop.body = body;
  // Loops typically don't have a value type (VOID)
  return node;
}

// Helper: Generate a Block
HIRNode *HIRGenerator::createBlock(std::vector<HIRNode *> *statements) {
  HIRNode *node = new HIRNode(ASTKind::AST_BLOCK);
  if (statements) node->blockStmts = statements;
  return node;
}

// Helper: Lower a function definition/declaration
HIRNode *HIRGenerator::createFnDef(ASTNode *node) {
  const char *loweredName = node->fn_def.symbolName
                                ? node->fn_def.symbolName
                                : node->fn_def.name;
  if (!node->fn_def.owner && strcmp(node->fn_def.name, "main") == 0 &&
      (!node->type || !ctx->semantic.isNumeric(node->type->base))) {
    panic(node->loc, SEM_RETURN_TYPE_MISMATCH,
          "main requires return stmt or mumeric return datatype");
  }
  // Create the specific Function node
  HIRNode *fn_node = new HIRNode(ASTKind::AST_FN);

  // Allocate the vectors now that they are pointers
  fn_node->fn.params = new std::vector<SA::Param*>();
  fn_node->fn.body = new std::vector<HIRNode*>();

  fn_node->fn.name = strdup(loweredName);
  fn_node->fn.isInternal = node->fn_def.isStatic && !node->fn_def.owner;
  fn_node->type = node->type ? node->type : 
      new SA::Type(VOID, nullptr); // Function return type
  fn_node->fn.paramCount = node->fn_def.paramCount;
  fn_node->loc = node->loc;

  currParams.clear();

  // 1. Flatten Parameters: Convert frontend array to mid-end vector
  for (int i = 0; i < node->fn_def.paramCount; i++) {
    SA::Param* p = new SA::Param();
    p->name = strdup(node->fn_def.params[i].name);
    p->type = node->fn_def.params[i].type;
    p->is_variadic = node->fn_def.params[i].is_variadic;
    currParams.insert(p->name);
    if (p->is_variadic && p->type && p->type->base == LIST) {
      p->type->size = 0;
      fn_node->fn.params->push_back(p);
    } else {
      fn_node->fn.params->push_back(p);
    }
  }

  // 2. Flatten Body: Transform recursive AST_SEQ into a linear vector
  const std::string savedSelfClass = currSelfClass;
  currSelfClass = node->fn_def.owner && !node->fn_def.isStatic
                      ? node->fn_def.owner
                      : "";
  if (node->fn_def.body) {
    flattenSeq(node->fn_def.body, fn_node->fn.body);
  }
  currSelfClass = savedSelfClass;

  return fn_node;
}

// Helper: Generate a Function Call
HIRNode *HIRGenerator::createCall(const char *fn_name, std::vector<HIRNode *> *args,
                      SA::Type *ret_type) {
  HIRNode *node = new HIRNode(ASTKind::AST_CALL);
  node->call.targetFb = strdup(fn_name);
  node->call.args = args;
  node->call.initFunction = nullptr;
  node->call.initElementType = nullptr;
  node->call.initAggregate = false;
  node->type = ret_type;
  return node;
}
