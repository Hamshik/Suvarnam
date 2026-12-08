#include "shared/HIRNode.hpp"
#include "middle-end/HIRGen/HIRGen.hpp"

HIRNode *HIRGenerator::handleAssign(ASTNode* node) {
  HIRNode *target = nullptr;

  switch (node->assign.lhs->kind) {
  case AST_VAR: {
    target = generate(node->assign.lhs);
    target->isglobal = node->assign.lhs->isglobal;
    break;
  }

  case AST_INDEX: {
    node->assign.lhs->index.islhs = true;
    target = generate(node->assign.lhs);
    break;
  }

  case AST_MEMBER: {
    target = generate(node->assign.lhs);
    break;
  }

  case AST_STATIC_MEMBER: {
    target = generate(node->assign.lhs);
    break;
  }

  case AST_UNOP: {
    if (node->assign.lhs->unop.op != OP_DEREF)
      break;

    target = generate(node->assign.lhs);
    break;
  }

  case AST_TERNARY:

  default:
    fprintf(stderr,
            "[HIRGen] Error: Unhandled Assignment LHS kind %d at line %zu\n",
            node->assign.lhs->kind, (size_t)node->loc.firstLn);
    return nullptr;
  }

  if (node->assign.rhs && node->assign.rhs->kind == AST_TERNARY &&
      node->assign.op == OP_ASSIGN && node->assign.lhs->kind == AST_VAR) {
    auto *block = new HIRNode(ASTKind::AST_BLOCK);
    block->blockStmts = new std::vector<HIRNode *>();
    block->type = node->type;
    block->loc = node->loc;

    HIRNode *nullValue = new HIRNode(ASTKind::AST_NULL);
    nullValue->type = node->type;
    nullValue->loc = node->assign.rhs->loc;
    HIRNode *initialize =
        createAssign(target, nullValue, OP_ASSIGN, node->assign.isDec);
    initialize->isglobal = node->isglobal;
    initialize->isDynamic = node->isDynamic;
    initialize->isMutable = node->ismut;
    initialize->hasMutableInfo = true;
    initialize->loc = node->loc;
    block->blockStmts->push_back(initialize);

    HIRNode *ifNode = new HIRNode(ASTKind::AST_IF);
    ifNode->ifStmt.cond = generate(node->assign.rhs->ternary.cond);
    ifNode->type = nullptr;
    ifNode->loc = node->assign.rhs->loc;
    auto makeBranchAssign = [&](ASTNode *value) {
      HIRNode *branchTarget = cloneNode(target);
      HIRNode *branchValue = generate(value);
      HIRNode *branch =
          createAssign(branchTarget, branchValue, OP_ASSIGN, false);
      branch->isglobal = node->isglobal;
      branch->loc = value->loc;
      return branch;
    };
    ifNode->ifStmt.thenBranch =
        makeBranchAssign(node->assign.rhs->ternary.thenExpr);
    ifNode->ifStmt.elseBranch =
        makeBranchAssign(node->assign.rhs->ternary.elseExpr);
    block->blockStmts->push_back(ifNode);
    block->blockStmts->push_back(cloneNode(target));
    return block;
  }

  HIRNode *value = generate(node->assign.rhs);

  auto n = createAssign(target, value, node->assign.op, node->assign.isDec);

  n->isglobal = node->isglobal;
  n->isDynamic = node->isDynamic;
  n->isMutable = node->ismut;
  n->hasMutableInfo = true;
  n->loc = node->loc;

  return n;
}