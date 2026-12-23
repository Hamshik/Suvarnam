#pragma once

#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/import.hpp"
#include "shared/enums.h"
#include "shared/structs.h"

#include <string>
#include <unordered_set>
#include <vector>

extern bool isError;
extern size_t err_no;
extern size_t warn_no;
extern bool isWarning;
extern ASTNode *root;
extern bool nonStaticType;
extern bool emitDesugaredSource;

struct ResolvedSig {
  SA::Type *ret;
  size_t paramCount;
  bool exists;
};

class Semantic {
  bool globalVarAllowed = true;
  DataTypes fnRet = UNKNOWN;
  int isInFn = 0;
  int inLoop = 0;
  SA::Type *currFnRet = nullptr;
  std::string currClass;
  bool currFnStatic = false;
  size_t checkDepth = 0;

  void regGlobalVarAndFn(ASTNode*);
  void registerGlobalVariables(ASTNode*);
  void validateStructLayouts(ASTNode *);
  SA::Type* handleNum(ASTNode*, SA::Type*&);
  SA::Type *checkExprImpl(ASTNode *, SA::Type *&);

  SA::Type *listHandle(ASTNode *, SA::Type *type = nullptr);
  bool isList(ASTNode *);
  SA::Type *idxHandle(ASTNode *);
  void idxAssign(ASTNode *&, ASTNode *&, SA::Type *&);

  SA::Type *unop(ASTNode *, SA::Type *type = nullptr);
  ASTNode* getBaseVar(const char*);

  SA::Type *binop(ASTNode *, SA::Type *type = nullptr);

  SA::Type *assign(ASTNode *, SA::Type *type = nullptr);
  bool validateAssign(ASTNode*, SA::Type*, SA::Type*);
  bool verifyExprPathIsMut(ASTNode*);
  void processDecl(ASTNode* ,SA::Type*& ,SA::Type*);
  void resolveTargetType(ASTNode *, SA::Type *&);
  const char* getSafeName(ASTNode *);
  void resloveNestedNumeric(ASTNode *, SA::Type *);
  ASTNode* getBaseVarNode(ASTNode *);

  SA::Type *fn(ASTNode *);
  SA::Type *ret(ASTNode *);
  SA::Type *call(ASTNode *);
  bool resolveCallTarget(ASTNode *, std::string &);
  bool checkCallArguments(ASTNode *, const ResolvedSig &, FnSymbol *, int);
  bool checkCallArgument(ASTNode *, ASTNode *, SA::Type *);
  bool checkNonVariadicCallArguments(ASTNode *, const ResolvedSig &, FnSymbol *,
                                     int);
  bool checkBuiltinVariadicCallArguments(ASTNode *);
  bool checkUserVariadicCallArguments(ASTNode *, FnSymbol *, int, size_t);
  bool fnAlwaysReturns(ASTNode *);
  ResolvedSig getCallSig(const char *);

  SA::Type *checkUncondBranch(ASTNode *n, SA::Type *type);
  SA::Type *checkWhileLoop(ASTNode *n, SA::Type *type);
  SA::Type *checkRange(ASTNode *n, SA::Type *type);
  SA::Type *checkForLoop(ASTNode *n, SA::Type *type);

  SA::Type *checkStruct(ASTNode *n, SA::Type *&type);
  SA::Type *checkStructInit(ASTNode *n, SA::Type *&type);
  SA::Type *checkNew(ASTNode *n);
  SA::Type *checkDelete(ASTNode *n);
  const Fields *resolveStructInitField(
      ASTNode *initializer, const std::string &structName, ASTNode *entry,
      size_t index, bool named,
      std::unordered_set<std::string> &initialized, ASTNode *&value);
  bool validateStructInitFieldValue(ASTNode *initializer, const Fields *field,
                                    ASTNode *value);
  bool checkStructInitRequiredFields(
      ASTNode *initializer, const std::string &structName,
      const std::vector<ASTNode *> &entries, bool named,
      const std::unordered_set<std::string> &initialized);
  SA::Type *checkStructMember(ASTNode *n);
  SA::Type *checkStaticMember(ASTNode *n);
  SA::Type *handleVar(ASTNode *n, SA::Type *&type);
  SA::Type *handleIf(ASTNode *n);
  SA::Type *ternary(ASTNode *n, SA::Type *&type);
  struct EnumValueState {
    bool hasNextValue = true;
    int64_t nextValue = 0;
    SA::Type *type = nullptr;
  };
  bool registerEnumDeclaration(ASTNode *, const std::string &);
  bool checkEnumClassConstructor(const std::string &, FnSymbol *&,
                                 ResolvedSig &);
  bool checkEnumClassVariant(ASTNode *, SA::Type *, FnSymbol *,
                             const ResolvedSig &);
  SA::Type *checkPlainEnumVariantValue(ASTNode *, const char *,
                                       const std::string &, EnumValueState &);
  SA::Type *checkEnum(ASTNode* n, SA::Type *&type);
public:
  bool importParseFailed = false;
  static bool isNumeric(DataTypes);
  static void checkErr();
  static DataTypes promote(DataTypes, DataTypes);
  static void forceNumericType(ASTNode *, DataTypes);
  static bool literalFitsType(const ASTNode *, DataTypes);
  static bool isUnsignedNumeric(DataTypes);
  static bool isSignedNumeric(DataTypes);
  static bool isInt(DataTypes);
  static int numericBits(DataTypes);
  static void typeError(ASTNode *, const char *);
  static bool typesAreEqual(SA::Type *a, SA::Type *b);
  static bool typesAreCompatible(SA::Type *actual, SA::Type *expected);

  void main(ASTNode *);
  SA::Type *checkExpr(ASTNode *, SA::Type *&);
  SA::Type *checkExpr(ASTNode *n) {
    SA::Type *dummy = nullptr;
    return checkExpr(n, dummy);
  }

  Semantic() = default;

  SA::CompilerContext* ctx;
  Importer* importer;
};
