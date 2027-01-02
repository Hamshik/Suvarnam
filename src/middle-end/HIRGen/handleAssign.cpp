#include "shared/HIRNode.hpp"
#include "middle-end/HIRGen/HIRGen.hpp"

HIRNode *HIRGenerator::handleAssign(ASTNode* node) {
  const auto &assign = node->as<ASTAssign>();
  HIRNode *target = nullptr;

  switch (assign.lhs->kind) {
  case AST_VAR: {
    target = generate(assign.lhs);
    target->isglobal = assign.lhs->isglobal;
    break;
  }

  case AST_INDEX: {
    assign.lhs->as<ASTIndex>().islhs = true;
    target = generate(assign.lhs);
    break;
  }

  case AST_MEMBER: {
    target = generate(assign.lhs);
    break;
  }

  case AST_STATIC_MEMBER: {
    target = generate(assign.lhs);
    break;
  }

  case AST_UNOP: {
    if (assign.lhs->as<ASTUnop>().op != OP_DEREF)
      break;

    target = generate(assign.lhs);
    break;
  }

  case AST_TERNARY:

  default:
    fprintf(stderr,
            "[HIRGen] Error: Unhandled Assignment LHS kind %d at line %zu\n",
            assign.lhs->kind, (size_t)node->loc.firstLn);
    return nullptr;
  }

  if (assign.rhs && assign.rhs->kind == AST_TERNARY &&
      assign.op == OP_ASSIGN && assign.lhs->kind == AST_VAR) {
    const auto &ternary = assign.rhs->as<ASTTernary>();
    auto *block = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
    auto *stmts = new std::vector<HIRNode *>();
    block->as<HIRBlock>().stmts = stmts;
    block->type = node->type;
    block->loc = node->loc;

    HIRNode *nullValue = makeHIRNode(ctx->arena, ASTKind::AST_NULL);
    nullValue->type = node->type;
    nullValue->loc = assign.rhs->loc;
    HIRNode *initialize =
        createAssign(target, nullValue, OP_ASSIGN, assign.isDec);
    initialize->isglobal = node->isglobal;
    initialize->isDynamic = node->isDynamic;
    initialize->isMutable = node->ismut;
    initialize->hasMutableInfo = true;
    initialize->loc = node->loc;
    stmts->push_back(initialize);

    HIRNode *ifNode = makeHIRNode(ctx->arena, ASTKind::AST_IF);
    auto &ifStmt = ifNode->as<HIRIf>();
    ifStmt.cond = generate(ternary.cond);
    ifNode->type = nullptr;
    ifNode->loc = assign.rhs->loc;
    auto makeBranchAssign = [&](ASTNode *value) {
      HIRNode *branchTarget = cloneNode(target);
      HIRNode *branchValue = generate(value);
      HIRNode *branch =
          createAssign(branchTarget, branchValue, OP_ASSIGN, false);
      branch->isglobal = node->isglobal;
      branch->loc = value->loc;
      return branch;
    };
    ifStmt.thenBranch =
        makeBranchAssign(ternary.thenExpr);
    ifStmt.elseBranch =
        makeBranchAssign(ternary.elseExpr);
    stmts->push_back(ifNode);
    stmts->push_back(cloneNode(target));
    return block;
  }

  HIRNode *value = generate(assign.rhs);

  auto n = createAssign(target, value, assign.op, assign.isDec);

  n->isglobal = node->isglobal;
  n->isDynamic = node->isDynamic;
  n->isMutable = node->ismut;
  n->hasMutableInfo = true;
  n->loc = node->loc;

  return n;
}