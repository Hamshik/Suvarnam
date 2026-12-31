#include "SymbolTable/BuiltinRegistry.hpp"
#include "codegen/codegen.hpp"
#include "shared/structs.h"
#include <cstring>
#include <llvm-22/llvm/Support/Error.h>

extern SemanticSymTable *semanticSymbols;

FnHelper::FnHelper(IRGen &irGen)
    : irGen(irGen), mod(irGen.mod), ctx(irGen.ctx), b(irGen.b),
      entryBuilder(irGen.entryBuilder) {}


Function *FnHelper::getOrAddSymPrototype(const std::string &name) {
  FnSymbol *symbol = semanticSymbols->fnFind(name.c_str());
  if (!symbol)
    return nullptr;

  std::vector<llvm::Type *> params;
  params.reserve(symbol->paramCount);
  for (int i = 0; i < symbol->paramCount; ++i) {
    if (!symbol->params || !symbol->params[i].type)
      return nullptr;

    const SA::Param &param = symbol->params[i];
    params.push_back(param.is_variadic && param.type->base == LIST
                         ? irGen.sliceType()
                         : irGen.irType(param.type));
  }

  llvm::Type *return_type = symbol->ret ? irGen.irType(symbol->ret)
                                        : llvm::Type::getInt32Ty(ctx);
  if (symbol->ret && return_type->isVoidTy() &&
      symbol->ret->kind == SA::PRIMITIVE && symbol->ret->base == UNKNOWN)
    return_type = llvm::Type::getInt32Ty(ctx);

  FunctionType *type = FunctionType::get(return_type, params, false);
  const bool internal = symbol->node_ptr &&
                        symbol->node_ptr->as<ASTFnDef>().otherInfo->isStatic &&
                        symbol->node_ptr->as<ASTFnDef>().otherInfo->owner.empty();
  return Function::Create(type,
                          internal ? Function::InternalLinkage
                                   : Function::ExternalLinkage,
                          name, mod);
}

Function *FnHelper::getOrAddPrototypes(HIRNode *fn_ast) {
  const auto &fnNode = fn_ast->as<HIRFn>();
  std::vector<llvm::Type *> params;
  for (const auto &p : *fnNode.params) {
    params.push_back(p.is_variadic && p.type && p.type->base == LIST
                         ? irGen.sliceType()
                         : irGen.irType(p.type));
  }
  llvm::Type *retTy = irGen.irType(fn_ast->type);
  if (retTy->isVoidTy() && fn_ast->type->kind == SA::PRIMITIVE &&
      fn_ast->type->base == UNKNOWN)
    retTy = llvm::Type::getInt32Ty(ctx);
  FunctionType *ft = FunctionType::get(retTy, params, false);
  Function *fn = mod.getFunction(fnNode.name);
  if (!fn) {
    fn = Function::Create(ft,
                          fnNode.isInternal ? Function::InternalLinkage
                                            : Function::ExternalLinkage,
                          fnNode.name, mod);
  }
  return fn;
}

void FnHelper::emitFn(HIRNode *fn_ast) {
  const auto &fnNode = fn_ast->as<HIRFn>();
  Function *fn = getOrAddPrototypes(fn_ast);
  if (!fn)
    return;

  BasicBlock *entry = BasicBlock::Create(ctx, "entry", fn);
  b.SetInsertPoint(entry);

  // 🎯 FIX: Force entryBuilder to point directly to the beginning of the entry
  // block. This guarantees that any alloca instruction is injected at the very
  // top of main().
  entryBuilder.SetInsertPoint(entry, entry->begin());

  Codegen::Scope locals;

  // Add function arguments to local scope if necessary
  size_t idx = 0;
  for (auto &arg : fn->args()) {
    const SA::Param &param = (*fnNode.params)[idx];
    const char *pname = param.name;
    if (param.is_variadic && param.type && param.type->base == LIST) {
      auto *dataStorage = entryBuilder.CreateAlloca(
          irGen.irType(param.type), nullptr, pname);
      b.CreateStore(&arg, dataStorage);
      locals[pname] = dataStorage;
    } else {
      llvm::Type *t = arg.getType();
      AllocaInst *alloca_inst = entryBuilder.CreateAlloca(t, nullptr, pname);
      b.CreateStore(&arg, alloca_inst);
      locals[pname] = alloca_inst;
    }
    idx++;
  }

  for (auto stmt : *fnNode.body)
    // Process function body block
    irGen.emitExpr(stmt, locals);

  // Fallback return if block isn't explicitly terminated
  if (!irGen.blockTerminated()) {
    if (fn->getReturnType()->isVoidTy()) {
      b.CreateRetVoid();
    } else {
      b.CreateRet(ConstantInt::get(fn->getReturnType(), 0));
    }
  }
}

static bool isVariadicBuiltin_call(const HIRNode *n) {
  if (!n || n->kind != AST_CALL) {
    return false;
  }
  const auto &call = n->as<HIRCall>();
  if (call.targetFb.empty()) {
    return false;
  }

  BuiltinFunction *builtin =
      BuiltinRegistry::instance().lookup(call.targetFb.c_str());
  if (!builtin) {
    return false;
  }

  for (auto *param : builtin->param_types) {
    if (param && param->type->base == UNKNOWN) {
      return true;
    }
  }

  return false;
}

llvm::Value *FnHelper::emitCall(HIRNode *n, Codegen::Scope &locals) {
  const auto &call = n->as<HIRCall>();
  argvec args;

  // 🔹 Evaluate arguments
  if (call.args) {
    for (HIRNode *arg_node : *call.args) {
      if (isVariadicBuiltin_call(n) && arg_node &&
          arg_node->kind == AST_LIST) {
        for (HIRNode *packed_arg : *arg_node->as<HIRElement>().elements) {
          llvm::Value *v = irGen.emitExpr(packed_arg, locals);
          if (!v)
            v = ConstantInt::get(llvm::Type::getInt32Ty(ctx), 0);
          args.push_back(v);
        }
        continue;
      }

      llvm::Value *v = irGen.emitExpr(arg_node, locals);
      if (!v)
        v = ConstantInt::get(llvm::Type::getInt32Ty(ctx), 0);
      args.push_back(v);
    }
  }

  const std::string &fname = call.targetFb;

  if (fname.empty()) {
    syserr("ERROR: function call with empty name\n");
  }

  // Build a small per-allocation callback, then let the runtime helper walk
  // the array and invoke it once for every element.
  if (fname == "init_all_elems" && call.initElementType &&
      args.size() >= 2) {
    llvm::Type *elementType = irGen.irType(call.initElementType);
    llvm::Value *count = args[1];
    if (!count->getType()->isIntegerTy(64))
      count = b.CreateIntCast(count, b.getInt64Ty(), false, "array.count");
    std::vector<llvm::Type *> capturedTypes;
    for (size_t i = 2; i < args.size(); ++i)
      capturedTypes.push_back(args[i]->getType());
    llvm::StructType *contextType = llvm::StructType::get(ctx, capturedTypes);
    llvm::AllocaInst *context = entryBuilder.CreateAlloca(contextType, nullptr,
                                                          "init_all_elems.context");
    for (size_t i = 2; i < args.size(); ++i) {
      llvm::Value *slot = b.CreateStructGEP(contextType, context, i - 2);
      b.CreateStore(args[i], slot);
    }

    std::string callbackName = "__initAllElemCallBack::" +
                               *(call.initElementType->objType);
    auto *callbackType = llvm::FunctionType::get(
        b.getVoidTy(), {llvm::PointerType::getUnqual(ctx),
                        llvm::PointerType::getUnqual(ctx)}, false);
    Function *callback = Function::Create(callbackType, Function::InternalLinkage,
                                           callbackName, mod);
    auto *callbackEntry = llvm::BasicBlock::Create(ctx, "entry", callback);
    llvm::IRBuilder<> callbackBuilder(callbackEntry);
    auto callbackArg = callback->arg_begin();
    llvm::Value *element = &*callbackArg++;
    llvm::Value *callbackContext = &*callbackArg;
    if (call.initAggregate) {
      llvm::Value *valuePtr = callbackBuilder.CreateStructGEP(contextType,
                                                               callbackContext, 0);
      callbackBuilder.CreateStore(callbackBuilder.CreateLoad(elementType, valuePtr),
                                  element);
    } else if (!call.initFunction.empty()) {
      Function *constructor = mod.getFunction(call.initFunction);
      if (!constructor)
        constructor = getOrAddSymPrototype(call.initFunction);
      if (!constructor)
        return nullptr;
      argvec constructorArgs{element};
      for (size_t i = 0; i < capturedTypes.size(); ++i) {
        llvm::Value *slot = callbackBuilder.CreateStructGEP(contextType,
                                                             callbackContext, i);
        constructorArgs.push_back(callbackBuilder.CreateLoad(capturedTypes[i], slot));
      }
      FunctionType *constructorType = constructor->getFunctionType();
      for (size_t i = 0; i < constructorArgs.size() &&
                          i < constructorType->getNumParams(); ++i) {
        llvm::Type *expected = constructorType->getParamType(i);
        if (constructorArgs[i]->getType() != expected &&
            expected->isIntegerTy() && constructorArgs[i]->getType()->isIntegerTy())
          constructorArgs[i] = callbackBuilder.CreateIntCast(constructorArgs[i], expected, true);
      }
      callbackBuilder.CreateCall(constructor, constructorArgs);
    }
    callbackBuilder.CreateRetVoid();

    const uint64_t elementSize = mod.getDataLayout().getTypeAllocSize(elementType).getFixedValue();
    FunctionCallee initializer = getBuiltinFn("init_all_elems");
    b.CreateCall(initializer, {args[0], count, b.getInt64(elementSize), callback,
                               context});
    return nullptr;
  }

  // 🔹 Directly inject the list size as a constant for the 'len' built-in
  if (fname == "len") {
    if (call.args && !call.args->empty()) {
      HIRNode *arg = call.args->front();
      if (arg && arg->type && arg->type->base == LIST && !args.empty())
        return b.CreateTruncOrBitCast(
            b.CreateExtractValue(args.front(), 1, "list.length"),
            llvm::Type::getInt32Ty(ctx), "len");
    }
  }

  if (fname == "_SA_free_ptr_list" &&
      args.size() == 2 && args[0]->getType()->isStructTy()) {
    llvm::Value *dataPtr = b.CreateExtractValue(args[0], 0, "list.data");
    llvm::Value *length = b.CreateExtractValue(args[0], 1, "list.length");
    FunctionCallee callee = getBuiltinFn("_SA_free_ptr_list");
    return b.CreateCall(callee, {dataPtr, length, args[1]});
  }

  // Find the function (either builtin or user-defined)
  FunctionCallee callee;
  if (BuiltinRegistry::instance().lookup(fname.c_str())) {
    callee = getBuiltinFn(fname);
  } else {
    callee = mod.getFunction(fname);
    if (!callee.getCallee())
      callee = getOrAddSymPrototype(fname);
  }

  if (!callee.getCallee()) {
    fprintf(stderr,
            "Codegen Error: Call to undefined function '%s' at line %zu\n",
            fname.c_str(), (size_t)n->loc.firstLn);
    return nullptr;
  }

  // 🔹 Match arguments to function signature using explicit casts
  FunctionType *ft = callee.getFunctionType();
  for (size_t i = 0; i < args.size() && i < ft->getNumParams(); ++i) {
    llvm::Type *expected = ft->getParamType(i);
    if (args[i]->getType() != expected) {
      if (expected->isIntegerTy() && args[i]->getType()->isIntegerTy()) {
        args[i] = b.CreateIntCast(args[i], expected, true);
      } else if (expected->isFloatingPointTy() &&
                 args[i]->getType()->isFloatingPointTy()) {
        args[i] = b.CreateFPCast(args[i], expected);
      } else if (expected->isPointerTy() && args[i]->getType()->isPointerTy()) {
        args[i] = b.CreatePointerCast(args[i], expected);
      } else if (expected->isPointerTy() && args[i]->getType()->isStructTy()) {
        args[i] = b.CreateExtractValue(args[i], 0, "list.data");
      }
    }
  }

  return b.CreateCall(callee, args);
}
