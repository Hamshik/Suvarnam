#pragma once
#include "constantFolder/eval.hpp"
#include "shared/HIRNode.hpp"
#include "shared/enums.h"
#include "shared/structs.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#define assignCases(assign_op, bin_op)                                         \
  case OP_kind::assign_op:                                                     \
    node->as<HIRAssign>().value =                                              \
        createBinOp(OP_kind::bin_op, cloneNode(target), value, value->type);   \
    break;
class HIRGenerator {
  // Accumulates side-effect statements synthesized during nested expression
  // lowering
  std::vector<HIRNode *> sideEffectBuf;
  size_t temVarCounter = 0;
  std::unordered_set<std::string> currParams;
  std::unordered_map<std::string, ConstValue> constGlobalVars;
  std::unordered_map<std::string, HIRNode *> nonConstVar;
  std::vector<HIRNode *> pendingGlobalInits;
  HIRNode *sharedGlobalInit = nullptr;
  size_t moduleGenerationDepth = 0;
  std::string currSelfClass;
  SA::CompilerContext *ctx;

  void classifyGlobals(HIRNode *module);

  ASTNode *resolveStructInitValue(ASTNode *initializer,
                                  const Fields &declaration, size_t index,
                                  const std::vector<ASTNode *> &entries,
                                  bool named);
  Fields *emitStructInitField(const Fields &declaration, ASTNode *value,
                              size_t index);
  HIRNode *emitNew(ASTNode *node);
  HIRNode *emitDelete(ASTNode *node);

public:
  explicit HIRGenerator(SA::CompilerContext *ctx) : ctx(ctx) {}

  template <typename T, typename... Args> T *makeArena(Args &&...args) {
    return ctx->arena.make<T>(std::forward<Args>(args)...);
  }

  bool isParam(const std::string &name) const;
  const std::unordered_map<std::string, ConstValue> &getConstGlobals() const {
    return constGlobalVars;
  }
  const std::unordered_map<std::string, HIRNode *> &getNonConstVars() const {
    return nonConstVar;
  }

  HIRNode *createFnDef(ASTNode *);
  HIRNode *createCall(const char *, std::vector<HIRNode *> *, SA::Type *);
  HIRNode *createWhileLoop(HIRNode *, HIRNode *);
  HIRNode *createBlock(std::vector<HIRNode *> *);
  HIRNode *createLiteral(SA::Value, SA::Type *, ASTKind);
  HIRNode *createBinOp(OP_kind_t, HIRNode *, HIRNode *, SA::Type *);
  HIRNode *createAssign(HIRNode *, HIRNode *, OP_kind_t op = OP_ASSIGN,
                        bool isDec = true);
  HIRNode *createIfStmt(HIRNode *, HIRNode *, HIRNode *);
  HIRNode *createVar(ASTNode *);

  HIRNode *generateModule(ASTNode *);
  HIRNode *emitForLoop(ASTNode *);
  HIRNode *emitCall(ASTNode *);
  HIRNode *emitWhileLoop(ASTNode *);
  HIRNode *emitIdx(ASTNode *);
  HIRNode *emitForRange(ASTNode *);
  HIRNode *emitForIterableObj(ASTNode *);
  HIRNode *cloneNode(const HIRNode *);
  HIRNode *emitClassDecl(ASTNode *);
  HIRNode *emitStructInit(ASTNode *);
  HIRNode *emitStructMember(ASTNode *);
  void lowerStatements(ASTNode *, std::vector<HIRNode *> *);
  void lowerStatements(const std::vector<ASTNode *> *,
                       std::vector<HIRNode *> *);
  HIRNode* emitEnum(ASTNode*);
  HIRNode *generate(ASTNode *node);
  HIRNode *handleAssign(ASTNode *);
};

bool writeDesugaredSource(const HIRNode *root, const std::string &path);
