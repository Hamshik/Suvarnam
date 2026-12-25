#include "HIRGen/HIRGen.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "SymbolTable/HIR_SymbolTable.hpp"
#include "semantic/semantic.hpp"
#include "shared/HIRNode.hpp"
#include "shared/enums.h"
#include "shared/structs.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void panic(SA::Location loc, errc_t code, const char *detail);
unsigned __int128 SA_parse_u128(const char *str, int *ok);
__int128 SA_parse_i128(const char *str, int *ok);
SA::Value handle_num(ASTNode *node);

// Main entry point: Lower a generic front-end node to MAST
HIRNode *HIRGenerator::generate(ASTNode *node) {
  if (!node)
    return nullptr;

  switch (node->kind) {
  case AST_NUM: {
    SA::Value val = handle_num(node);
    HIRNode *m_node = createLiteral(val, node->type, ASTKind::AST_NUM);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_VAR: {
    return createVar(node);
  }

  case AST_UNOP: {
    HIRNode *m_node = new HIRNode(ASTKind::AST_UNOP);
    m_node->binary.op = node->unop.op;
    m_node->binary.left = generate(node->unop.operand);
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_STR: {
    HIRNode *m_node =
        createLiteral((SA::Value){.chars = node->literal.raw}, node->type, ASTKind::AST_STR);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_CHAR: {
    HIRNode *m_node =
        createLiteral((SA::Value){.chars = node->literal.raw}, node->type, ASTKind::AST_CHAR);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_BOOL: {
    HIRNode *m_node = createLiteral(
        (SA::Value){.bval = node->literal.raw[0] == 't' ? true : false},
        node->type, ASTKind::AST_BOOL);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_NULL: {
    HIRNode *m_node = new HIRNode(ASTKind::AST_NULL);
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_TERNARY: {
    HIRNode *ifNode = new HIRNode(ASTKind::AST_IF);
    ifNode->ifStmt.cond = generate(node->ternary.cond);
    ifNode->ifStmt.thenBranch = generate(node->ternary.thenExpr);
    ifNode->ifStmt.elseBranch = generate(node->ternary.elseExpr);
    ifNode->type = nullptr;
    ifNode->loc = node->loc;
    return ifNode;
  }

  case AST_RANGE: {
    HIRNode *m_node = new HIRNode(ASTKind::AST_RANGE);
    m_node->range.start = generate(node->range.start);
    m_node->range.end = generate(node->range.end);
    m_node->range.step =
        node->range.step ? generate(node->range.step) : nullptr;
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_IMPORT: {
    HIRNode *m_node = new HIRNode(ASTKind::AST_IMPORT);
    m_node->name = strdup(node->importNode.path);
    m_node->type = node->type;
    m_node->loc = node->loc;
    auto module = ctx->sym.getMod(node->importNode.path);
    
    HIRNode *imported_node = generateModule(module->ast);
    SA::HIR_SymbolTable::loadOrCreateMod(m_node->name, imported_node);
    
    return m_node;
  }

  case AST_BINOP: {
    HIRNode *m_node = createBinOp(node->bin.op, generate(node->bin.left),
                                       generate(node->bin.right), node->type);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_ASSIGN:
    return handleAssign(node);

  case AST_SEQ: {
    HIRNode *block = new HIRNode(ASTKind::AST_BLOCK);
    block->blockStmts = new std::vector<HIRNode *>();

    // Clear the tracking buffers for the new sequence stream
    sideEffectBuf.clear();

    // Handle flattening of the original node tree elements
    std::vector<HIRNode *> raw_flattened_stmts;
    flattenSeq(node, &raw_flattened_stmts);

    // Drain the side-effects and sequence steps into the finalized block
    for (auto *stmt : raw_flattened_stmts) {
      // If processing a statement emitted side-effects, insert those first!
      if (!sideEffectBuf.empty()) {
        block->blockStmts->insert(block->blockStmts->end(),
                                   sideEffectBuf.begin(),
                                   sideEffectBuf.end());
        sideEffectBuf.clear();
      }
      block->blockStmts->push_back(stmt);
    }

    block->loc = node->loc;
    return block;
  }

  case AST_FN:
    return createFnDef(node);

  case AST_CALL:
    return emitCall(node);

  case AST_LIST: {
    HIRNode *elements = new HIRNode(ASTKind::AST_LIST);
    elements->element.elements = new std::vector<HIRNode *>();
    flattenSeq(node->list.elements, elements->element.elements);

    elements->type = node->type;
    if (elements->type)
      elements->type->size = elements->element.elements->size();
    elements->isSlice = true;
    elements->loc = node->loc;
    return elements;
  }

  case AST_INDEX:
    return emitIdx(node);

  case AST_MEMBER:
    return emitStructMember(node);

  case AST_STATIC_MEMBER: {
    HIRNode *variable = new HIRNode(ASTKind::AST_VAR);
    const std::string loweredName =
        std::string(node->staticMember.className) + "::" +
        *node->staticMember.name;
    variable->name = strdup(loweredName.c_str());
    variable->type = node->type;
    variable->isglobal = true;
    variable->isMutable = node->staticMember.is_mutable;
    variable->hasMutableInfo = true;
    variable->loc = node->loc;
    return variable;
  }

  case AST_FOR:
    return emitForLoop(node);

  case AST_WHILE:
    return emitWhileLoop(node);

  case AST_IF: {
    HIRNode *if_node = new HIRNode(ASTKind::AST_IF);
    if_node->ifStmt.cond = generate(node->ifnode.cond);
    if_node->ifStmt.thenBranch = generate(node->ifnode.thenBranch);
    if_node->ifStmt.elseBranch =
        node->ifnode.elseBranch ? generate(node->ifnode.elseBranch) : nullptr;
    if_node->type = node->type;
    if_node->loc = node->loc;
    return if_node;
  }

  case AST_BLOCK: {
    HIRNode *block = new HIRNode(ASTKind::AST_BLOCK);
    block->blockStmts = new std::vector<HIRNode *>();
    if (node->block.block)
      flattenSeq(node->block.block, block->blockStmts);
    block->loc = node->loc;
    return block;
  }

  case AST_RETURN: {
    HIRNode *return_node = new HIRNode(ASTKind::AST_RETURN);
    return_node->type = node->type;
    return_node->loc = node->loc;
    return_node->ret.value = generate(node->ret.value);
    return return_node;
  }

  case AST_CONTINUE:
    return new HIRNode(ASTKind::AST_CONTINUE);
  
  case AST_BREAK:
    return new HIRNode(ASTKind::AST_BREAK);

  case AST_CLASS:
    return emitClassDecl(node);

  case AST_CLASS_INIT:
    return emitStructInit(node);

  case AST_NEW:
    return emitNew(node);
  case AST_DELETE:
    return emitDelete(node);

  case AST_ENUM:
    return emitEnum(node);
  default:
    fprintf(stderr, "[HIRGen] Error: Unhandled AST node kind %d at line %zu\n",
            node->kind, (size_t)node->loc.firstLn);
    return nullptr;
  }
}

namespace {

ASTKind literalKindForType(const SA::Type *type) {
  if (!type || type->kind != SA::PRIMITIVE)
    return AST_NULL;
  if(Semantic::isNumeric(type->base))
    return AST_NUM;
  
  switch (type->base) {
  case BOOL:
    return AST_BOOL;
  case STRINGS:
    return AST_STR;
  case CHARACTER:
    return AST_CHAR;
  default:
    return AST_NULL;
  }
}

} // namespace

void HIRGenerator::classifyGlobals(HIRNode *module) {
  if (!module || module->kind != AST_BLOCK || !module->blockStmts)
    return;

  std::vector<HIRNode *> initStmts;

  for (HIRNode *stmt : *module->blockStmts) {
    if (!stmt)
      continue;

    if (stmt->kind != AST_ASSIGN || !stmt->isglobal || !stmt->assign.isDec)
      continue;

    HIRNode *target = stmt->assign.target;
    if (!target || target->kind != AST_VAR || !target->name ||
        target->name[0] == '\0')
      continue;

    const std::string name(target->name);
    SA::Type *valueType = stmt->type ? stmt->type : target->type;
    auto makeNullNode = [&]() {
      auto *nullInit = new HIRNode(ASTKind::AST_NULL);
      nullInit->type = valueType;
      nullInit->loc = stmt->loc;
      return nullInit;
    };

    if (!stmt->assign.value) {
      nonConstVar[name] = stmt;
      stmt->assign.value = makeNullNode();
      continue;
    }

    ConstValue result = isConst(stmt->assign.value, constGlobalVars);
    if (result.isConst) {
      constGlobalVars[name] = result;
      ASTKind litKind = literalKindForType(result.type);
      if (litKind != AST_NULL && stmt->assign.value->kind != litKind) {
        HIRNode *folded = createLiteral(result.value, result.type, litKind);
        folded->loc = stmt->assign.value->loc;
        stmt->assign.value = folded;
      }
      continue;
    }

    nonConstVar[name] = stmt;
    HIRNode *origValue = stmt->assign.value;
    stmt->assign.value = makeNullNode();

    HIRNode *initTarget = cloneNode(target);
    initTarget->isglobal = true;
    HIRNode *initAssign =
        createAssign(initTarget, origValue, OP_ASSIGN, false);
    initAssign->isglobal = true;
    initAssign->isDynamic = stmt->isDynamic;
    initAssign->isMutable = stmt->isMutable;
    initAssign->hasMutableInfo = stmt->hasMutableInfo;
    initAssign->type = stmt->type;
    initAssign->loc = stmt->loc;
    initStmts.push_back(initAssign);
  }

  if (!pendingGlobalInits.empty()) {
    initStmts.insert(initStmts.end(), pendingGlobalInits.begin(),
                     pendingGlobalInits.end());
    pendingGlobalInits.clear();
  }

  if (initStmts.empty() || !sharedGlobalInit || !sharedGlobalInit->fn.body)
    return;
  sharedGlobalInit->fn.body->insert(sharedGlobalInit->fn.body->end(),
                                    initStmts.begin(), initStmts.end());
}

HIRNode *HIRGenerator::generateModule(ASTNode *node) {
  const bool isRootModule = moduleGenerationDepth == 0;
  if (isRootModule) {
    sharedGlobalInit = new HIRNode(ASTKind::AST_FN);
    sharedGlobalInit->fn.name = strdup("globalInit");
    sharedGlobalInit->fn.params = new std::vector<SA::Param *>();
    sharedGlobalInit->fn.body = new std::vector<HIRNode *>();
    sharedGlobalInit->fn.paramCount = 0;
    sharedGlobalInit->fn.isInternal = true;
    sharedGlobalInit->type = new SA::Type(VOID, nullptr);
    if (node)
      sharedGlobalInit->loc = node->loc;
  }

  ++moduleGenerationDepth;

  HIRNode *lowered = generate(node);
  HIRNode *module = lowered;
  if (!module || module->kind != AST_BLOCK) {
    module = new HIRNode(ASTKind::AST_BLOCK);
    module->blockStmts = new std::vector<HIRNode *>();
    if (lowered)
      module->blockStmts->push_back(lowered);
    if (node)
      module->loc = node->loc;
  }

  classifyGlobals(module);

  --moduleGenerationDepth;
  if (isRootModule && sharedGlobalInit && sharedGlobalInit->fn.body &&
      !sharedGlobalInit->fn.body->empty()) {
    module->blockStmts->insert(module->blockStmts->begin(), sharedGlobalInit);
    for (HIRNode *stmt : *module->blockStmts) {
      if (!stmt || stmt->kind != AST_FN || !stmt->fn.name ||
          strcmp(stmt->fn.name, "main") != 0)
        continue;
      if (!stmt->fn.body)
        stmt->fn.body = new std::vector<HIRNode *>();
      HIRNode *initCall = createCall("globalInit", new std::vector<HIRNode *>(),
                                     new SA::Type(VOID, nullptr));
      initCall->loc = stmt->loc;
      stmt->fn.body->insert(stmt->fn.body->begin(), initCall);
      break;
    }
  }
  if (isRootModule)
    sharedGlobalInit = nullptr;
  return module;
}
