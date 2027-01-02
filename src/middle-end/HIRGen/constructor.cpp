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

  HIRNode *node = makeHIRNode(ctx->arena, kind);

  node->as<SA::Value>() = value;
  node->type = type ? type : ctx->arena.make<SA::Type>(base, nullptr);
  if (node->type && node->type->base == UNKNOWN)
    node->type->base = base;
  return node;
}

// Helper: Generate a Binary Operation
HIRNode *HIRGenerator::createBinOp(OP_kind_t op, HIRNode *left, HIRNode *right,
                           SA::Type *result_type) {
  HIRNode *node = makeHIRNode(ctx->arena, ASTKind::AST_BINOP);
  auto &binary = node->as<HIRBinary>();
  binary.op = op;
  binary.left = left;
  binary.right = right;
  node->type = result_type;
  return node;
}

HIRNode *HIRGenerator::cloneNode(const HIRNode *src) {
    if (!src)
        return nullptr;

    HIRNode *dst = makeHIRNode(ctx->arena, src->kind);

    dst->type = src->type;
    dst->loc = src->loc;
    dst->isglobal = src->isglobal;
    dst->isDynamic = src->isDynamic;
    dst->isMutable = src->isMutable;
    dst->hasMutableInfo = src->hasMutableInfo;

    switch (src->kind) {
        case AST_VAR:
        case AST_FUNCTION_REF:
            dst->as<std::string>() = src->as<std::string>();
            break;

        case AST_UNOP: {
            const auto &srcBin = src->as<HIRBinary>();
            auto &dstBin = dst->as<HIRBinary>();
            dstBin.op = srcBin.op;
            dstBin.left = cloneNode(srcBin.left);
            break;
        }

        case AST_INDEX: {
            const auto &srcIdx = src->as<HIRIndex>();
            auto &dstIdx = dst->as<HIRIndex>();
            dstIdx.target = cloneNode(srcIdx.target);
            dstIdx.idx = srcIdx.idx;
            dstIdx.islhs = srcIdx.islhs;
            break;
        }

        case AST_MEMBER: {
            const auto &srcMem = src->as<HIRMemberAccess>();
            auto &dstMem = dst->as<HIRMemberAccess>();
            dstMem.target = cloneNode(srcMem.target);
            dstMem.index = srcMem.index;
            dstMem.name = srcMem.name;
            break;
        }

        case AST_BINOP: {
            const auto &srcBin = src->as<HIRBinary>();
            auto &dstBin = dst->as<HIRBinary>();
            dstBin.op = srcBin.op;
            dstBin.left = cloneNode(srcBin.left);
            dstBin.right = cloneNode(srcBin.right);
            break;
        }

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
    HIRNode *node = makeHIRNode(ctx->arena, ASTKind::AST_ASSIGN);
    auto &assign = node->as<HIRAssign>();

    assign.target = target;
    assign.isDec = isDec;
  
  switch (op) {
    case OP_kind::OP_ASSIGN:
      assign.value = value;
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
  assign.isDec = isDec;
  return node;
}

// Helper: Generate a Universal Loop (While)
HIRNode *HIRGenerator::createWhileLoop(HIRNode *cond, HIRNode *body) {
  HIRNode *node = makeHIRNode(ctx->arena, ASTKind::AST_WHILE);
  auto &whileLoop = node->as<HIRWhile>();
  whileLoop.cond = cond;
  whileLoop.body = body;
  // Loops typically don't have a value type (VOID)
  return node;
}

// Helper: Generate a Block
HIRNode *HIRGenerator::createBlock(std::vector<HIRNode *> *statements) {
  HIRNode *node = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
  if (statements) node->as<HIRBlock>().stmts = statements;
  return node;
}

// Helper: Lower a function definition/declaration
HIRNode *HIRGenerator::createFnDef(ASTNode *node) {
  const auto &fn_def = node->as<ASTFnDef>();
  const std::string &loweredName =
      !fn_def.otherInfo->symbolName.empty() ? fn_def.otherInfo->symbolName : fn_def.name;
  if (fn_def.otherInfo->owner.empty() && fn_def.name == "main" &&
      (!node->type || !ctx->semantic.isNumeric(node->type->base))) {
    panic(node->loc, SEM_RETURN_TYPE_MISMATCH,
          "main requires return stmt or mumeric return datatype");
  }
  // Create the specific Function node
  HIRNode *fn_node = makeHIRNode(ctx->arena, ASTKind::AST_FN);
  auto &fn = fn_node->as<HIRFn>();

  // Allocate the vectors now that they are pointers
  fn.params = new std::vector<SA::Param>();
  fn.body = new std::vector<HIRNode*>();

  fn.name = loweredName;
  fn.isInternal = fn_def.otherInfo->isStatic && fn_def.otherInfo->owner.empty();
  fn_node->type = node->type ? node->type : 
      ctx->arena.make<SA::Type>(VOID, nullptr); // Function return type
  fn_node->loc = node->loc;

  currParams.clear();

  // 1. Flatten Parameters: Convert frontend array to mid-end vector
  for (const SA::Param &sourceParam : fn_def.params) {
    SA::Param p = sourceParam;
    p.name = strdup(sourceParam.name);
    currParams.insert(p.name);
    if (p.is_variadic && p.type && p.type->base == LIST) {
      p.type->size = 0;
      fn.params->push_back(p);
    } else {
      fn.params->push_back(p);
    }
  }

  // 2. Lower Body into linear vector
  const std::string savedSelfClass = currSelfClass;
  currSelfClass = !fn_def.otherInfo->owner.empty() && !fn_def.otherInfo->isStatic
                      ? fn_def.otherInfo->owner
                      : "";
  if (fn_def.body) {
    lowerStatements(fn_def.body, fn.body);
  }
  currSelfClass = savedSelfClass;

  return fn_node;
}

// Helper: Generate a Function Call
HIRNode *HIRGenerator::createCall(const char *fn_name, std::vector<HIRNode *> *args,
                      SA::Type *ret_type) {
  HIRNode *node = makeHIRNode(ctx->arena, ASTKind::AST_CALL);
  auto &call = node->as<HIRCall>();
  call.targetFb = fn_name ? fn_name : "";
  call.args = args;
  call.initElementType = nullptr;
  call.initAggregate = false;
  node->type = ret_type;
  return node;
}
