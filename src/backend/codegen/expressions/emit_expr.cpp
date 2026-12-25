#include "SymbolTable/SymbolTableInternal.hpp"
#include "codegen/codegen.hpp"
#include <llvm/IR/Value.h>
#include <vector>

struct LoopContext {
  BasicBlock *continuationBB;
  BasicBlock *exitBB;
};
extern std::vector<LoopContext> loopStack;
extern SemanticSymTable *semanticSymbols;
llvm::Value *IRGen::handleExternalGlobalVar(const std::string &varName) {
  auto varInfo = semanticSymbols->getTopScope(varName.c_str());

  if (!varInfo) return nullptr;
  // Create a new global variable in the LLVM module
  llvm::Type *varType = irType(varInfo->type);
  llvm::GlobalVariable *newGlobalVar = new llvm::GlobalVariable(
      mod, varType, false, llvm::GlobalValue::ExternalLinkage, nullptr,
      varName);

  return newGlobalVar;
}

llvm::Value *IRGen::emitExpr(HIRNode *n, Codegen::Scope &locals) {
  if (!n)
    return nullptr;
  if (blockTerminated())
    return nullptr;

  switch (n->kind) {
  case AST_FN:
    // function bodies handled separately
    return nullptr;

  case AST_FUNCTION_REF: {
    const std::string functionName = n->name ? n->name : "";
    llvm::Function *function = mod.getFunction(functionName);
    if (!function)
      function = fnHelper.getOrAddSymPrototype(functionName);
    if (!function) {
      fprintf(stderr, "Codegen Error: Undefined function reference '%s'\n",
              functionName.c_str());
      return nullptr;
    }
    return function;
  }

  case AST_NUM:
    return emitNum(n);
  case AST_BOOL:
    return ConstantInt::get(llvm::Type::getInt1Ty(ctx), n->val.bval ? 1 : 0);

  case AST_NULL: {
    llvm::Type *valueType = irType(n->type);
    return valueType && !valueType->isVoidTy()
               ? llvm::Constant::getNullValue(valueType)
               : nullptr;
  }

  case AST_STR:
    return strHelper.emitStr(n);

  case AST_SIZEOF: {
    llvm::Type *sizedType = irType(n->type);
    if (!sizedType || !sizedType->isSized())
      return nullptr;
    const uint64_t size =
        mod.getDataLayout().getTypeAllocSize(sizedType).getFixedValue();
    return ConstantInt::get(llvm::Type::getInt64Ty(ctx), size);
  }

  case AST_CHAR:
    return strHelper.emitChar(n);

  case AST_VAR: {
    const std::string varName = n->name ? n->name : "unnamed_tmp";

    Module *m = b.GetInsertBlock()->getModule();
    llvm::Value *foundVal = nullptr;

    if (n->isglobal) {
      foundVal = m->getGlobalVariable(varName, true);
      if (!foundVal)
        foundVal = handleExternalGlobalVar(varName);
    } else {
      foundVal = locals.lookup(varName);
      if (!foundVal)
        foundVal = m->getGlobalVariable(varName, true);
    }

    if (!foundVal && semanticSymbols && b.GetInsertBlock()) {
      Function *currentFn = b.GetInsertBlock()->getParent();
      const std::string fnName = currentFn->getName().str();
      const size_t separator = fnName.rfind("::");
      llvm::Value *selfStorage = locals.lookup("self");
      if (separator != std::string::npos && selfStorage) {
        const std::string owner = fnName.substr(0, separator);
        const Fields *field = semanticSymbols->structField(owner, varName);
        if (field) {
          llvm::Value *selfPtr = selfStorage;
          if (auto *alloca = llvm::dyn_cast<AllocaInst>(selfStorage))
            selfPtr = b.CreateLoad(alloca->getAllocatedType(), alloca,
                                   "self.object");
          auto *structType = llvm::dyn_cast_or_null<llvm::StructType>(
              irType(new SA::Type(new std::string(owner), nullptr)));
          if (structType && selfPtr && selfPtr->getType()->isPointerTy() &&
              field->index < structType->getNumElements()) {
            auto *fieldPtr = b.CreateStructGEP(
                structType, selfPtr, static_cast<unsigned>(field->index),
                field->name + ".ptr");
            llvm::Type *fieldType = irType(field->type);
            if (fieldType)
              return b.CreateLoad(fieldType, fieldPtr, field->name + ".field");
          }
        }
      }
    }

    if (foundVal) {
      llvm::Type *valueType = n->type ? irType(n->type) : nullptr;

      if (GlobalVariable *global_var = dyn_cast<GlobalVariable>(foundVal)) {
        return b.CreateLoad(valueType ? valueType : global_var->getValueType(),
                            global_var, varName);
      }

      if (AllocaInst *alloca_inst = dyn_cast<AllocaInst>(foundVal)) {
        return b.CreateLoad(valueType ? valueType : alloca_inst->getAllocatedType(),
                            alloca_inst, varName);
      }

      return foundVal;
    }

    fprintf(stderr,
            "Codegen Error: Undefined variable '%s' evaluated at runtime"
            "at line %zu col %zu\n",
            varName.c_str(), n->loc.firstLn, n->loc.firstCol);
    return nullptr;
  }

  case AST_UNOP:
    return emitUnop(n, locals);

  case AST_BINOP:
    return emitBinop(n, locals);

  case AST_ASSIGN:
    return emitAssign(n, locals);

  case AST_CALL:
    return fnHelper.emitCall(n, locals);

  case AST_WHILE:
    return emitWhileloop(n, locals);

  case AST_IF:
    return emitIf(n, locals);

  case AST_BLOCK: {
    // ITERATIVE processing of block statements
    llvm::Value *lastVal = nullptr;
    for (auto stmt : *n->blockStmts) {
      // If the current instruction stream is truly terminated (e.g., a return),
      // we skip the rest of this specific block.
      if (blockTerminated())
        break;

      lastVal = emitExpr(stmt, locals);
    }
    return lastVal;
  }

  case AST_RETURN: {
    llvm::Value *v = emitExpr(n->ret.value, locals);

    if (!blockTerminated()) {
      if (v)
        b.CreateRet(v);
      else
        b.CreateRetVoid();
    }
    return v;
  }

  case AST_BREAK: {
    if (!loopStack.empty()) {
      auto &currentLoop = loopStack.back();
      b.CreateBr(currentLoop.exitBB);
    }
    return nullptr;
  }

  case AST_CONTINUE: {
    if (!loopStack.empty()) {
      b.CreateBr(loopStack.back().continuationBB);
    }
    return nullptr;
  }

  case AST_IMPORT: {
    // Import is handled superatly
    return nullptr;
  }

  case AST_LIST:
    return generateList(n, locals);

  case AST_MEMBER: {
    llvm::Value *target = emitExpr(n->memberAccess.target, locals);
    HIRNode *memberTarget = n->memberAccess.target;
    if (memberTarget && memberTarget->type &&
        memberTarget->type->kind == SA::PRIMITIVE &&
        memberTarget->type->base == LIST &&
        n->memberAccess.name == "size") {
      if (!target || !target->getType()->isStructTy() ||
          target->getType()->getStructNumElements() < 2) {
        fprintf(stderr, "Codegen Error: List size requires a list value\n");
        return nullptr;
      }
      return b.CreateTruncOrBitCast(
          b.CreateExtractValue(target, 1, "list.length"),
          llvm::Type::getInt32Ty(ctx), "list.size");
    }
    if (!target)
      return nullptr;

    SA::Type *objectType = memberTarget ? memberTarget->type : nullptr;
    if (objectType && objectType->kind == SA::PRIMITIVE &&
        objectType->base == PTR)
      objectType = objectType->inner;
    auto *structType = llvm::dyn_cast_or_null<llvm::StructType>(
        objectType ? irType(objectType) : target->getType());
    if (!structType || structType->isOpaque())
      return nullptr;

    size_t fieldIndex = n->memberAccess.index;
    if (semanticSymbols && objectType &&
        objectType->kind == SA::USER_DEFINED && objectType->objType) {
      const Fields *field = semanticSymbols->structField(
          *objectType->objType, n->memberAccess.name);
      if (!field) {
        fprintf(stderr, "Codegen Error: Struct '%s' has no field '%s'\n",
                objectType->objType->c_str(),
                n->memberAccess.name.c_str());
        return nullptr;
      }
      fieldIndex = field->index;
    }
    if (fieldIndex >= structType->getNumElements())
      return nullptr;

    if (memberTarget && memberTarget->type &&
        memberTarget->type->kind == SA::PRIMITIVE &&
        memberTarget->type->base == PTR) {
      auto *fieldPtr = b.CreateStructGEP(
          structType, target, static_cast<unsigned>(fieldIndex),
          n->memberAccess.name + ".ptr");
      llvm::Type *fieldType = irType(n->type);
      return fieldType ? b.CreateLoad(fieldType, fieldPtr,
                                      n->memberAccess.name + ".field")
                       : nullptr;
    }
    return b.CreateExtractValue(
        target, static_cast<unsigned>(fieldIndex),
        n->memberAccess.name + ".field");
  }

  case AST_CLASS:
    return nullptr;

  case AST_CLASS_INIT: {
    if (!n->type || !n->classInit.fields)
      return nullptr;

    llvm::Type *valueType = irType(n->type);
    if (!valueType || !valueType->isStructTy())
      return nullptr;

    llvm::Value *value = llvm::UndefValue::get(valueType);
    for (Fields *field : *n->classInit.fields) {
      if (!field || field->nodePtrKind != Fields::NodePtrKind::HIR ||
          !field->nodePtr.hirNode)
        return nullptr;
      llvm::Value *fieldValue = emitExpr(field->nodePtr.hirNode, locals);
      if (!fieldValue ||
          field->index >= llvm::cast<llvm::StructType>(valueType)->getNumElements())
        return nullptr;
      fieldValue = coerceValue(fieldValue, field->nodePtr.hirNode->type,
                               field->type);
      if (!fieldValue) {
        fprintf(stderr,
                "Codegen Error: Failed to coerce field '%s' in '%s' "
                "initializer at line %zu\n",
                field->name.c_str(),
                n->classInit.name ? n->classInit.name : "<struct>",
                (size_t)n->loc.firstLn);
        return nullptr;
      }
      value = b.CreateInsertValue(value, fieldValue,
                                  static_cast<unsigned>(field->index),
                                  field->name + ".init");
    }
    return value;
  }

  case AST_INDEX:
    return generateListAccess(n, locals);
  case AST_PTR_INDEX:
    return generateListElementPtr(n, locals);
  case AST_PTR_SLOT_INDEX:
    return generateListElementPtr(n, locals);

  default:
    printf("Warning: Unhandled MAST node kind %d in codegen\n", n->kind);
    return nullptr;
  }
}
