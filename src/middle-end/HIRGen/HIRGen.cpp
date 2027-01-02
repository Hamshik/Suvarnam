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

#include "utils/error_handler/error.h"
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
    const auto &unop = node->as<ASTUnop>();
    HIRNode *m_node = makeHIRNode(ctx->arena, ASTKind::AST_UNOP);
    auto &binary = m_node->as<HIRBinary>();
    binary.op = unop.op;
    binary.left = generate(unop.operand);
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_STR: {
    HIRNode *m_node =
        createLiteral((SA::Value){.chars = const_cast<char *>(node->as<ASTLiteral>().raw.c_str())}, node->type, ASTKind::AST_STR);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_CHAR: {
    HIRNode *m_node =
        createLiteral((SA::Value){.chars = const_cast<char *>(node->as<ASTLiteral>().raw.c_str())}, node->type, ASTKind::AST_CHAR);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_BOOL: {
    const auto &raw = node->as<ASTLiteral>().raw;
    HIRNode *m_node = createLiteral(
        (SA::Value){.bval = !raw.empty() && raw[0] == 't'},
        node->type, ASTKind::AST_BOOL);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_NULL: {
    HIRNode *m_node = makeHIRNode(ctx->arena, ASTKind::AST_NULL);
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_TERNARY: {
    const auto &ternary = node->as<ASTTernary>();
    HIRNode *ifNode = makeHIRNode(ctx->arena, ASTKind::AST_IF);
    auto &ifStmt = ifNode->as<HIRIf>();
    ifStmt.cond = generate(ternary.cond);
    ifStmt.thenBranch = generate(ternary.thenExpr);
    ifStmt.elseBranch = generate(ternary.elseExpr);
    ifNode->type = nullptr;
    ifNode->loc = node->loc;
    return ifNode;
  }

  case AST_RANGE: {
    const auto &srcRange = node->as<ASTRange>();
    HIRNode *m_node = makeHIRNode(ctx->arena, ASTKind::AST_RANGE);
    auto &range = m_node->as<HIRRange>();
    range.start = generate(srcRange.start);
    range.end = generate(srcRange.end);
    range.step =
        srcRange.step ? generate(srcRange.step) : nullptr;
    m_node->type = node->type;
    m_node->loc = node->loc;
    return m_node;
  }

  case AST_IMPORT: {
    const std::string &importPath = node->as<std::string>();
    HIRNode *m_node = makeHIRNode(ctx->arena, ASTKind::AST_IMPORT);
    m_node->as<std::string>() = importPath;
    m_node->type = node->type;
    m_node->loc = node->loc;
    auto module = ctx->sym.getMod(importPath.c_str());
    
    HIRNode *imported_node = generateModule(module->ast);
    SA::HIR_SymbolTable::loadOrCreateMod(m_node->as<std::string>().c_str(), imported_node);
    
    return m_node;
  }

  case AST_BINOP: {
    const auto &bin = node->as<ASTBinop>();
    HIRNode *m_node = createBinOp(bin.op, generate(bin.left),
                                  generate(bin.right), node->type);
    if (m_node)
      m_node->loc = node->loc;
    return m_node;
  }

  case AST_ASSIGN:
    return handleAssign(node);

  case AST_LIST: {
    HIRNode *elements = makeHIRNode(ctx->arena, ASTKind::AST_LIST);
    auto *list = new std::vector<HIRNode *>();
    elements->as<HIRElement>().elements = list;
    lowerStatements(&node->as<ASTList>().elements, list);

    elements->type = node->type;
    if (elements->type)
      elements->type->size = list->size();
    elements->isSlice = true;
    elements->loc = node->loc;
    return elements;
  }

  case AST_INDEX:
    return emitIdx(node);

  case AST_MEMBER:
    return emitStructMember(node);

  case AST_STATIC_MEMBER: {
    const auto &sm = node->as<ASTStaticMember>();
    HIRNode *variable = makeHIRNode(ctx->arena, ASTKind::AST_VAR);
    variable->as<std::string>() = sm.className + "::" + sm.name;
    variable->type = node->type;
    variable->isglobal = true;
    variable->isMutable = sm.is_mutable;
    variable->hasMutableInfo = true;
    variable->loc = node->loc;
    return variable;
  }

  case AST_FOR:
    return emitForLoop(node);

  case AST_WHILE:
    return emitWhileLoop(node);

  case AST_IF: {
    const auto &srcIf = node->as<ASTIf>();
    HIRNode *if_node = makeHIRNode(ctx->arena, ASTKind::AST_IF);
    auto &ifStmt = if_node->as<HIRIf>();
    ifStmt.cond = generate(srcIf.cond);
    ifStmt.thenBranch = generate(srcIf.thenBranch);
    ifStmt.elseBranch =
        srcIf.elseBranch ? generate(srcIf.elseBranch) : nullptr;
    if_node->type = node->type;
    if_node->loc = node->loc;
    return if_node;
  }

  case AST_BLOCK: {
    HIRNode *block = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
    auto *stmts = new std::vector<HIRNode *>();
    block->as<HIRBlock>().stmts = stmts;
    lowerStatements(&node->as<ASTBlock>().stmts, stmts);
    block->loc = node->loc;
    return block;
  }

  case AST_RETURN: {
    HIRNode *return_node = makeHIRNode(ctx->arena, ASTKind::AST_RETURN);
    return_node->type = node->type;
    return_node->loc = node->loc;
    return_node->as<HIRRet>().value = generate(node->as<ASTRet>().value);
    return return_node;
  }

  case AST_CONTINUE:
    return makeHIRNode(ctx->arena, ASTKind::AST_CONTINUE);
  
  case AST_BREAK:
    return makeHIRNode(ctx->arena, ASTKind::AST_BREAK);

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
  auto *block = module && module->kind == AST_BLOCK ? module->tryAs<HIRBlock>() : nullptr;
  if (!block || !block->stmts)
    return;

  std::vector<HIRNode *> initStmts;

  for (HIRNode *stmt : *block->stmts) {
    if (!stmt)
      continue;

    if (stmt->kind != AST_ASSIGN || !stmt->isglobal)
      continue;
    auto &assign = stmt->as<HIRAssign>();
    if (!assign.isDec)
      continue;

    HIRNode *target = assign.target;
    if (!target || target->kind != AST_VAR)
      continue;
    const std::string &name = target->as<std::string>();
    if (name.empty())
      continue;

    SA::Type *valueType = stmt->type ? stmt->type : target->type;
    auto makeNullNode = [&]() {
      auto *nullInit = makeHIRNode(ctx->arena, ASTKind::AST_NULL);
      nullInit->type = valueType;
      nullInit->loc = stmt->loc;
      return nullInit;
    };

    if (!assign.value) {
      nonConstVar[name] = stmt;
      assign.value = makeNullNode();
      continue;
    }

    ConstValue result = isConst(assign.value, constGlobalVars);
    if (result.isConst) {
      constGlobalVars[name] = result;
      ASTKind litKind = literalKindForType(result.type);
      if (litKind != AST_NULL && assign.value->kind != litKind) {
        HIRNode *folded = createLiteral(result.value, result.type, litKind);
        folded->loc = assign.value->loc;
        assign.value = folded;
      }
      continue;
    }

    nonConstVar[name] = stmt;
    HIRNode *origValue = assign.value;
    assign.value = makeNullNode();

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

  if (initStmts.empty() || !sharedGlobalInit)
    return;
  auto &initFn = sharedGlobalInit->as<HIRFn>();
  if (!initFn.body)
    return;
  initFn.body->insert(initFn.body->end(), initStmts.begin(), initStmts.end());
}

HIRNode *HIRGenerator::generateModule(ASTNode *node) {
  const bool isRootModule = moduleGenerationDepth == 0;
  if (isRootModule) {
    sharedGlobalInit = makeHIRNode(ctx->arena, ASTKind::AST_FN);
    auto &initFn = sharedGlobalInit->as<HIRFn>();
    initFn.name = "globalInit";
    initFn.params = new std::vector<SA::Param>();
    initFn.body = new std::vector<HIRNode *>();
    initFn.isInternal = true;
    sharedGlobalInit->type = ctx->arena.make<SA::Type>(VOID, nullptr);
    if (node)
      sharedGlobalInit->loc = node->loc;
  }

  ++moduleGenerationDepth;

  HIRNode *lowered = generate(node);
  HIRNode *module = lowered;
  if (!module || module->kind != AST_BLOCK) {
    module = makeHIRNode(ctx->arena, ASTKind::AST_BLOCK);
    auto *stmts = new std::vector<HIRNode *>();
    module->as<HIRBlock>().stmts = stmts;
    if (lowered)
      stmts->push_back(lowered);
    if (node)
      module->loc = node->loc;
  }

  classifyGlobals(module);

  --moduleGenerationDepth;
  if (isRootModule && sharedGlobalInit) {
    auto &initFn = sharedGlobalInit->as<HIRFn>();
    auto &moduleBlock = module->as<HIRBlock>();
    if (initFn.body && !initFn.body->empty()) {
      moduleBlock.stmts->insert(moduleBlock.stmts->begin(), sharedGlobalInit);
      for (HIRNode *stmt : *moduleBlock.stmts) {
        if (!stmt || stmt->kind != AST_FN)
          continue;
        auto &fn = stmt->as<HIRFn>();
        if (fn.name != "main")
          continue;
        if (!fn.body)
          fn.body = new std::vector<HIRNode *>();
        HIRNode *initCall = createCall("globalInit", new std::vector<HIRNode *>(),
                                       ctx->arena.make<SA::Type>(VOID, nullptr));
        initCall->loc = stmt->loc;
        fn.body->insert(fn.body->begin(), initCall);
        break;
      }
    }
  }
  if (isRootModule)
    sharedGlobalInit = nullptr;
  return module;
}
