#include "codegen/codegen.hpp"
#include <llvm/IR/Instructions.h>
#include "semantic/semantic.hpp"
#include <functional>

extern SemanticSymTable *semanticSymbols;

llvm::Value *IRGen::generateStructFieldPtr(HIRNode *member,
                                           Codegen::Scope &locals) {
  if (!member || member->kind != AST_MEMBER)
    return nullptr;

  const auto &memberAccess = member->as<HIRMemberAccess>();
  HIRNode *target = memberAccess.target;
  if (!target)
    return nullptr;

  llvm::Value *targetPtr = nullptr;
  if (target->kind == AST_MEMBER) {
    targetPtr = generateStructFieldPtr(target, locals);
  } else if (target->kind == AST_UNOP &&
             target->as<HIRBinary>().op == OP_DEREF) {
    targetPtr = emitExpr(target->as<HIRBinary>().left, locals);
  } else if (target->kind == AST_VAR) {
    const std::string &name = target->as<std::string>();
    Module *module = b.GetInsertBlock()->getModule();
    targetPtr = target->isglobal ? module->getGlobalVariable(name, true)
                                 : locals.lookup(name);
    if (!targetPtr)
      targetPtr = module->getGlobalVariable(name, true);
  }

  if (!targetPtr)
    return nullptr;

  SA::Type *objectType = target->type;
  if (objectType && objectType->kind == SA::PRIMITIVE &&
      objectType->base == PTR)
    objectType = objectType->inner;
  auto *structType = llvm::dyn_cast_or_null<llvm::StructType>(
      irType(objectType));
  if (!structType || structType->isOpaque() ||
      memberAccess.index >= structType->getNumElements())
    return nullptr;

  if (target->type && target->type->kind == SA::PRIMITIVE &&
      target->type->base == PTR) {
    llvm::Type *pointerType = irType(target->type);
    if (!targetPtr->getType()->isPointerTy())
      return nullptr;
    targetPtr = b.CreateLoad(pointerType, targetPtr, "object.ptr");
  }
  if (auto *alloca = llvm::dyn_cast<AllocaInst>(targetPtr)) {
    if (alloca->getAllocatedType()->isPointerTy())
      targetPtr = b.CreateLoad(alloca->getAllocatedType(), alloca,
                               "object.ptr");
  } else if (auto *global = llvm::dyn_cast<GlobalVariable>(targetPtr)) {
    if (global->getValueType()->isPointerTy())
      targetPtr = b.CreateLoad(global->getValueType(), global, "object.ptr");
  }

  return b.CreateStructGEP(
      structType, targetPtr,
      static_cast<unsigned>(memberAccess.index),
      memberAccess.name + ".ptr");
}

llvm::Value *IRGen::emitAssign(HIRNode *n, Codegen::Scope &locals) {
  const auto &assign = n->as<HIRAssign>();
  HIRNode *lhs = assign.target;
  if (!lhs)
    return nullptr;

  llvm::Value *targetPtr = nullptr;
  Module *m = b.GetInsertBlock()->getModule();
  
  /* -----------------------------------------------------------------
   * 1. THE ULTIMATE MULTI-DEREFERENCE CATCHER
   * ----------------------------------------------------------------- */
  bool is_deref = false;
  HIRNode *inner_expression = nullptr;

  // Track if the LHS is an explicit pointer dereference operation
  if (lhs->kind == AST_UNOP && lhs->as<HIRBinary>().op == OP_DEREF) {
      is_deref = true;
      inner_expression = lhs->as<HIRBinary>().left; // The expression right below the top deref
  } 

  if (is_deref && inner_expression) {      
      // 🎯 THE FIX: Evaluate the sub-tree expression directly. 
      // This automatically unwinds any inner deref layers recursively using op_handler.cpp!
      targetPtr = emitExpr(inner_expression, locals);
  }
  
  /* -----------------------------------------------------------------
   * 2. STANDARD VARIABLE STORAGE
   * ----------------------------------------------------------------- */
  else if (lhs->kind == AST_VAR) {
    const std::string &rawName = lhs->as<std::string>();
    const std::string name = !rawName.empty() ? rawName : "tmp_assign";
    auto isUnknownType = [](const SA::Type *type) {
      return !type ||
             (type->kind == SA::PRIMITIVE && type->base == UNKNOWN);
    };
    SA::Type *valueType = n->type;
    if (isUnknownType(valueType))
      valueType = lhs->type;
    if (isUnknownType(valueType) && assign.value)
      valueType = assign.value->type;
    llvm::Type *llvmValueType = irType(valueType);
    if (assign.isDec && !llvmValueType)
      return nullptr;

    if (assign.isDec) {
      if (n->isglobal) {
        targetPtr = m->getGlobalVariable(name, true);
        if (!targetPtr) {
          GlobalValue::LinkageTypes linkage =
              (name == "main") ? GlobalValue::ExternalLinkage
                               : GlobalValue::InternalLinkage;

          targetPtr =
              new GlobalVariable(*m, llvmValueType, false, linkage,
                                 Constant::getNullValue(llvmValueType), name);
        }
        locals.symbols[name] = targetPtr;
      } else if (b.GetInsertBlock() != nullptr) {
        llvm::Type *storageType =
            n->isDynamic
                ? llvm::ArrayType::get(llvm::Type::getInt8Ty(ctx), 32)
                : llvmValueType;
        targetPtr = getOrAddAlloca(name, storageType, locals);
        if (n->isDynamic)
          llvm::cast<llvm::AllocaInst>(targetPtr)->setAlignment(llvm::Align(16));
        locals.symbols[name] = targetPtr;
      }
    } else {
      auto it = locals.lookup(name);
      targetPtr = it && !n->isglobal ? it : m->getGlobalVariable(name, true);
    }
  } 
  
  /* -----------------------------------------------------------------
   * 3. ARRAY/LIST ELEMENT STORAGE
   * ----------------------------------------------------------------- */
  else if (lhs->kind == AST_INDEX || lhs->kind == AST_PTR_INDEX ||
           lhs->kind == AST_PTR_SLOT_INDEX) {
    targetPtr = generateListElementPtr(lhs, locals);
  } else if (lhs->kind == AST_MEMBER) {
    targetPtr = generateStructFieldPtr(lhs, locals);
  }

  if (!targetPtr && lhs->kind == AST_VAR && !lhs->as<std::string>().empty() &&
      semanticSymbols && b.GetInsertBlock()) {
    Function *currentFn = b.GetInsertBlock()->getParent();
    const std::string fnName = currentFn->getName().str();
    const size_t separator = fnName.rfind("::");
    llvm::Value *selfStorage = locals.lookup("self");
    if (separator != std::string::npos && selfStorage) {
      const std::string owner = fnName.substr(0, separator);
      const Fields *field =
          semanticSymbols->structField(owner, lhs->as<std::string>());
      if (field) {
        llvm::Value *selfPtr = selfStorage;
        if (auto *alloca = llvm::dyn_cast<AllocaInst>(selfStorage))
          selfPtr = b.CreateLoad(alloca->getAllocatedType(), alloca,
                                 "self.object");
        auto *structType = llvm::dyn_cast_or_null<llvm::StructType>(
            irType(SA::currentArena().make<SA::Type>(SA::currentArena().make<std::string>(owner), nullptr)));
        if (structType && selfPtr && selfPtr->getType()->isPointerTy() &&
            field->index < structType->getNumElements())
          targetPtr = b.CreateStructGEP(
              structType, selfPtr, static_cast<unsigned>(field->index),
              field->name + ".ptr");
      }
    }
  }

  if (!targetPtr) {
    printf("[Debug Assign] Error: Failed to resolve targetPtr!\n");
    return nullptr;
  }

  /* -----------------------------------------------------------------
   * 4. EVALUATE VALUE & EMIT STORE (2000)
   * ----------------------------------------------------------------- */
  llvm::Value *rhs = emitExpr(assign.value, locals);
  if (!rhs)
    return nullptr;

  llvm::Value *result = rhs;
  SA::Type *valueType = n->type;
  if (!valueType ||
      (valueType->kind == SA::PRIMITIVE && valueType->base == UNKNOWN))
    valueType = lhs->type;

  if (valueType && valueType->kind == SA::PRIMITIVE &&
      valueType->base == STRINGS)
    result = strHelper.toI8Ptr(result);
  else if (valueType && assign.value && assign.value->type &&
           valueType->kind == SA::PRIMITIVE &&
           assign.value->type->kind == SA::PRIMITIVE &&
           Semantic::isNumeric(valueType->base) &&
           Semantic::isNumeric(assign.value->type->base)) {
    result = coerceValue(result, assign.value->type, valueType);
    if (!result)
      return nullptr;
  }

  // This step creates the vital 'store i32 2000, ptr %targetPtr' instruction!
  b.CreateStore(result, targetPtr);

  return result;
}


void IRGen::emitGlobVar(HIRNode *n) {
  auto *rootBlock = n && n->kind == AST_BLOCK ? n->tryAs<HIRBlock>() : nullptr;
  // Recursive global emission must only stay in the top-level block.
  // We do not traverse into AST_FN nodes here.
  if (!rootBlock || !rootBlock->stmts)
    return;

  for (auto *stmt : *rootBlock->stmts) {
    if (stmt->kind == AST_ASSIGN && stmt->as<HIRAssign>().isDec) {
      const auto &assign = stmt->as<HIRAssign>();
      HIRNode *target = assign.target;
      if (!target || target->kind != AST_VAR) {
        continue; // Guard against "no symbol" linker errors
      }
      const std::string &name = target->as<std::string>();
      if (name.empty()) {
        continue;
      }
      SA::Type *valueType = stmt->type;
      if (!valueType ||
          (valueType->kind == SA::PRIMITIVE &&
           valueType->base == UNKNOWN))
        valueType = assign.target->type;
      if (!valueType)
        continue;
      if (mod.getGlobalVariable(name))
        continue;

      // Internal compiler variables (like loop counters) should use
      // InternalLinkage
      auto linkage = (name.find("\003") == 0) ? GlobalValue::InternalLinkage
                                            : GlobalValue::ExternalLinkage;

      llvm::Type *storageType =
          stmt->isDynamic
              ? llvm::ArrayType::get(llvm::Type::getInt8Ty(ctx), 32)
              : irType(valueType);
      llvm::Constant *initializer =
          stmt->isDynamic || !assign.value
              ? llvm::Constant::getNullValue(storageType)
              : tryEmitConst(assign.value);
      if (!initializer)
        panic(n->loc, INTERNAL_ERROR,
              "Failed to emit constant initializer for global variable");

      if (assign.value && assign.value->kind != AST_NULL &&
          valueType->kind == SA::PRIMITIVE && valueType->base == LIST) {
        if (!initializer || !initializer->getType()->isArrayTy()) {
          panic(n->loc, INTERNAL_ERROR,
                "Global list initializer must lower to an array constant");
        }

        llvm::Type *arrayTy = initializer->getType();
        std::string dataName = name + ".data";
        auto *dataGV = new GlobalVariable(mod, arrayTy, true,
                                          GlobalValue::ExternalLinkage,
                                          cast<llvm::Constant>(initializer),
                                          dataName);
        auto *ptrInit = ConstantExpr::getBitCast(dataGV,
                                                PointerType::getUnqual(ctx));
        llvm::Constant *lengthInit = ConstantInt::get(
            llvm::Type::getInt64Ty(ctx), cast<llvm::ArrayType>(arrayTy)->getNumElements());
        llvm::Constant *fields[] = {ptrInit, lengthInit};
        auto *listInit = ConstantStruct::get(sliceType(), fields);
        new GlobalVariable(mod, sliceType(), false, linkage, listInit,
                           name);
        continue;
      }

      llvm::Type *llvmValueType = irType(valueType);
      if (!llvmValueType)
        panic(stmt->loc, INTERNAL_ERROR,
              "Failed to resolve global variable type");
      if (initializer->getType() != llvmValueType)
        panic(stmt->loc, INTERNAL_ERROR,
              "Global initializer type does not match variable type");
      auto *global =
          new GlobalVariable(mod, storageType, false, linkage, initializer, name);
      if (stmt->isDynamic)
        global->setAlignment(llvm::Align(16));
    }
  }

  // Hoisted imported initializers can assign to globals defined in their
  // source modules. Declare those symbols in this module so LLVM can resolve
  // the references when the generated modules are linked together.
  std::function<void(HIRNode *)> declareInitGlobals = [&](HIRNode *node) {
    if (!node)
      return;
    if (node->kind == AST_VAR && node->isglobal) {
      const std::string &name = node->as<std::string>();
      if (!name.empty() && !mod.getGlobalVariable(name, true)) {
        SA::Type *valueType = node->type;
        llvm::Type *storageType = irType(valueType);
        if (storageType)
          new GlobalVariable(mod, storageType, false,
                             GlobalValue::ExternalLinkage, nullptr, name);
      }
    }

    switch (node->kind) {
    case AST_BLOCK:
      if (auto *block = node->tryAs<HIRBlock>(); block && block->stmts)
        for (HIRNode *child : *block->stmts)
          declareInitGlobals(child);
      break;
    case AST_FN: {
      const auto &fn = node->as<HIRFn>();
      if (fn.body)
        for (HIRNode *child : *fn.body)
          declareInitGlobals(child);
      break;
    }
    case AST_ASSIGN: {
      const auto &assign = node->as<HIRAssign>();
      declareInitGlobals(assign.target);
      declareInitGlobals(assign.value);
      break;
    }
    case AST_CALL: {
      const auto &call = node->as<HIRCall>();
      if (call.args)
        for (HIRNode *child : *call.args)
          declareInitGlobals(child);
      break;
    }
    case AST_UNOP:
      declareInitGlobals(node->as<HIRBinary>().left);
      break;
    case AST_BINOP: {
      const auto &binary = node->as<HIRBinary>();
      declareInitGlobals(binary.left);
      declareInitGlobals(binary.right);
      break;
    }
    case AST_MEMBER:
      declareInitGlobals(node->as<HIRMemberAccess>().target);
      break;
    case AST_INDEX: {
      const auto &idx = node->as<HIRIndex>();
      declareInitGlobals(idx.target);
      if (idx.idx)
        for (HIRNode *child : *idx.idx)
          declareInitGlobals(child);
      break;
    }
    default:
      break;
    }
  };
  for (auto *stmt : *rootBlock->stmts) {
    if (stmt && stmt->kind == AST_FN && stmt->as<HIRFn>().name == "globalInit")
      declareInitGlobals(stmt);
  }
}

AllocaInst *IRGen::getOrAddAlloca(const std::string &name, DataTypes t,
                                  Codegen::Scope &locals) {
  return getOrAddAlloca(name, irType(t), locals);
}

AllocaInst *IRGen::getOrAddAlloca(const std::string &name, llvm::Type *type,
                                  Codegen::Scope &locals) {

  // If it already exists on the stack, return it right away
  if (name[0] == '@')
    return nullptr;
  if (locals.lookup(name)) {
    return cast<AllocaInst>(locals[name]);
  }

  // 1. Get the parent function and entry block
  BasicBlock *entryBB = entryBuilder.GetInsertBlock();

  // 2. 🎯 THE PERMANENT FIX: Save the current insert point, then force
  // the builder to move to the absolute top of the entry block (before any
  // branches)
  auto savedIP = entryBuilder.saveIP();
  if (!entryBB->empty()) {
    entryBuilder.SetInsertPoint(&entryBB->front());
  } else {
    entryBuilder.SetInsertPoint(entryBB);
  }

  // 3. Create the type and stack allocation safely at the top
  AllocaInst *allocaInst =
      entryBuilder.CreateAlloca(type, nullptr, name);

  // 4. Restore the entryBuilder back to where it was so it doesn't disturb
  // anything else
  entryBuilder.restoreIP(savedIP);

  // 5. Register in local symbols map
  locals[name] = allocaInst;
  return allocaInst;
}
