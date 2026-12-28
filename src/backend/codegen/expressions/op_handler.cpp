#include "codegen/codegen.hpp"
#include "shared/enums.h"

llvm::Value *IRGen::emitBinop(HIRNode *n, Codegen::Scope &locals) {
  const auto &binary = n->as<HIRBinary>();
  llvm::Value *L = emitExpr(binary.left, locals);
  llvm::Value *R = emitExpr(binary.right, locals);
  if (!L || !R)
    return nullptr;

  bool is_float = is_float_dtype(n->type->base);
  bool is_unsigned = is_unsigned_dtype(n->type->base) || L->getType()->isPointerTy();

  Module *module = b.GetInsertBlock()->getModule();

  switch (binary.op) {

  case OP_ADD: {
    if (n->type->base == STRINGS) return strHelper.emitConcat(n, locals, L, R);

    return is_float ? b.CreateFAdd(L, R) : b.CreateAdd(L, R);
  }

  case OP_SUB:
    return is_float ? b.CreateFSub(L, R) : b.CreateSub(L, R);

  case OP_MUL:
    if (n->type->base == STRINGS) return strHelper.emitMulStrs(n, locals, L, R);
    return is_float ? b.CreateFMul(L, R) : b.CreateMul(L, R);

  case OP_DIV:
    if (is_float)
      return b.CreateFDiv(L, R);
    return is_unsigned ? b.CreateUDiv(L, R) : b.CreateSDiv(L, R);

  case OP_MOD:
    if (is_float)
      return b.CreateFRem(L, R);
    return is_unsigned ? b.CreateURem(L, R) : b.CreateSRem(L, R);

  case OP_POW:
    if (is_float) {
      auto *powFn = Intrinsic::getDeclarationIfExists(
          module, Intrinsic::pow, {L->getType()});
      return b.CreateCall(powFn, {L, R});
    }
    // integer pow NOT supported yet
    return nullptr;

  case OP_LSHIFT:
    return b.CreateShl(L, R);

  case OP_RSHIFT:
    return is_unsigned ? b.CreateLShr(L, R) : b.CreateAShr(L, R);

  case OP_BITAND:
    return b.CreateAnd(L, R);

  case OP_BITOR:
    return b.CreateOr(L, R);

  case OP_BITXOR:
    return b.CreateXor(L, R);

  case OP_AND:
    return b.CreateAnd(L, R, "logical.and");

  case OP_OR:
    return b.CreateOr(L, R, "logical.or");

  case OP_EQ:
    return is_float ? b.CreateFCmpOEQ(L, R) : b.CreateICmpEQ(L, R);

  case OP_NEQ:
    return is_float ? b.CreateFCmpONE(L, R) : b.CreateICmpNE(L, R);

  case OP_LT:
    if (is_float)
      return b.CreateFCmpOLT(L, R);
    return is_unsigned ? b.CreateICmpULT(L, R) : b.CreateICmpSLT(L, R);

  case OP_LE:
    if (is_float)
      return b.CreateFCmpOLE(L, R);
    return is_unsigned ? b.CreateICmpULE(L, R) : b.CreateICmpSLE(L, R);

  case OP_GT:
    if (is_float)
      return b.CreateFCmpOGT(L, R);
    return is_unsigned ? b.CreateICmpUGT(L, R) : b.CreateICmpSGT(L, R);

  case OP_GE:
    if (is_float)
      return b.CreateFCmpOGE(L, R);
    return is_unsigned ? b.CreateICmpUGE(L, R) : b.CreateICmpSGE(L, R);

  default:
    return nullptr;
  }
}

#define num_inc_OR_dec(LLVM_OPCODE, node, builder)                             \
  do {                                                                         \
    /* Convert your custom frontend SA::Type* to an actual llvm::Type* */        \
    llvm::Type* llvmTy = irType((node)->type->base);                          \
                                                                               \
    /* 1. Extract the name string into a local macro variable for legibility */\
    const std::string &var_name = (node)->as<HIRBinary>().left->as<std::string>(); \
                                                                               \
    /* 2. Lookup or create a local stack allocation (Must be a pointer!) */    \
    llvm::Value *val = getOrAddAlloca(var_name, (node)->type->base, locals); \
                                                                               \
    /* 3. If local lookup fails (null), fall back to looking up the global */  \
    llvm::Value *varPtr = val ? val : (builder).GetInsertBlock()->getModule()  \
            ->getGlobalVariable(var_name, true);                               \
                                                                               \
    if (!varPtr) {                                                             \
        fprintf(stderr, "Error: Variable %s not found!\n", var_name.c_str());  \
        return nullptr;                                                        \
    }                                                                          \
                                                                               \
    /* 4. Load the OLD value from memory using the converted LLVM SA::Type */      \
    llvm::Value *oldVal =                                                      \
        (builder).CreateLoad(llvmTy, varPtr, "old_val");                       \
                                                                               \
    /* 5. Create the constant '1' (Casting llvmTy to IntegerType) */           \
    llvm::Value *constantOne = ConstantInt::get(                         \
        cast<IntegerType>(llvmTy), 1);                             \
                                                                               \
    /* 6. Perform the operation (Add or Sub depending on macro argument) */    \
    llvm::Value *newVal =                                                      \
        (builder).CreateBinOp(LLVM_OPCODE, oldVal, constantOne, "new_val");    \
                                                                               \
    /* 7. Store the NEW value back into the variable's memory location */      \
    (builder).CreateStore(newVal, varPtr);                                     \
                                                                               \
    /* 8. Return the OLD value to the caller */                                \
    return oldVal;                                                             \
  } while (0)


llvm::Value *IRGen::emitUnop(HIRNode *n, Codegen::Scope &locals) {
  const auto &binary = n->as<HIRBinary>();
  switch (binary.op) {
  case OP_NEG: {
    llvm::Value *opnd = emitExpr(binary.left, locals);
    if (!opnd)
      return nullptr;
    return is_float_dtype(n->type->base) ? b.CreateFNeg(opnd)
                                         : b.CreateNeg(opnd);
  }
  case OP_NOT: {
    llvm::Value *opnd = emitExpr(binary.left, locals);
    if (!opnd)
      return nullptr;
    return b.CreateNot(opnd);
  }

  case OP_INC:
    num_inc_OR_dec(Instruction::Add, n, b);
  case OP_DEC:
    num_inc_OR_dec(Instruction::Sub, n, b);

  case OP_ADDR: {
    HIRNode *operand = binary.left;
    if (!operand)
      return nullptr;

    if (operand->kind == AST_VAR) {
      const std::string &varName = operand->as<std::string>();
      Module *module = b.GetInsertBlock()->getModule();
      llvm::Value *varPtr =
          operand->isglobal ? module->getGlobalVariable(varName, true)
                            : locals.lookup(varName);
      if (!varPtr)
        varPtr = module->getGlobalVariable(varName, true);
      if (varPtr)
        return varPtr;

      if (operand->isglobal) {
        fprintf(stderr, "Codegen Error: Undefined global '%s' in address expression\n",
                varName.c_str());
        return nullptr;
      }

      llvm::Type *valueType = irType(operand->type);
      return valueType ? getOrAddAlloca(varName, valueType, locals) : nullptr;
    }

    llvm::Value *value = emitExpr(operand, locals);
    llvm::Type *valueType = irType(operand->type);
    if (!value || !valueType)
      return nullptr;

    AllocaInst *temporary =
        entryBuilder.CreateAlloca(valueType, nullptr, "receiver.tmp");
    b.CreateStore(value, temporary);
    return temporary;
  }
  
  case OP_DEREF: {
    llvm::Value *ptr_val = emitExpr(binary.left, locals);
    if (!ptr_val) return nullptr;

    llvm::Type *targetTy =
        n->type && n->type->kind == SA::PRIMITIVE && n->type->base == PTR
            ? b.getPtrTy()
            : irType(n->type);
    if (!targetTy)
      return nullptr;

    return b.CreateLoad(targetTy, ptr_val, "deref_val");
  }

  default:
    return emitExpr(binary.left, locals);
  }
}
