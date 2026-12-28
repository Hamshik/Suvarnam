#include "codegen/codegen.hpp"
#include "SymbolTable/HIR_SymbolTable.hpp"
#include "shared/enums.h"
#include "utils/colors.h"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <string>
#include <unordered_set>
#include <vector>

std::vector<std::string> irOut;

/* ===================== TARGET SETUP ===================== */

TargetMachine *IRGen::setupTarget() {
  InitializeNativeTarget();
  InitializeNativeTargetAsmPrinter();
  InitializeNativeTargetAsmParser();

  std::string tripleStr = Triple::normalize(LLVM_DEFAULT_TARGET_TRIPLE);
  Triple triple(tripleStr);
  mod.setTargetTriple(triple);

  std::string error;
  const Target *target = TargetRegistry::lookupTarget(triple, error);
  if (!target) {
    std::cerr << "Target lookup failed: " << error << "\n";
    return nullptr;
  }

  TargetOptions opt;
  auto RM = std::optional<Reloc::Model>();

  TargetMachine *tm =
      target->createTargetMachine(triple, "generic", "", opt, RM);

  mod.setDataLayout(tm->createDataLayout());
  return tm;
}

void FnHelper::preDecAllUserFns(HIRNode *n) {
  auto *block = n && n->kind == AST_BLOCK ? n->tryAs<HIRBlock>() : nullptr;
  if (!block || !block->stmts)
    return;

  for (auto stmt : *block->stmts) {
    // Capture user function definitions and build empty declarations
    if (stmt->kind == AST_FN) {
      getOrAddPrototypes(stmt);
    } else if (stmt->kind == AST_IMPORT) {
      auto imported_mod = SA::HIR_SymbolTable::getMod(stmt->as<std::string>());
      if (imported_mod && imported_mod->hirNode) {
        preDecAllUserFns(imported_mod->hirNode);
      }
    }
  }
}

/* ===================== AST EMISSION ===================== */

void FnHelper::emitFns(HIRNode *root) {
  std::unordered_set<std::string> visited_modules;

  std::function<void(HIRNode *)> walk = [&](HIRNode *n) {
    if (!n)
      return;
    if (n->kind == AST_BLOCK) {
      if (auto *block = n->tryAs<HIRBlock>(); block && block->stmts) {
        for (auto stmt : *block->stmts)
          walk(stmt);
      }
    } else if (n->kind == AST_FN) {
      emitFn(n);
    }
  };

  walk(root);
}

/* ===================== IR OUTPUT ===================== */

bool IRGen::emitIR(const std::string &path, std::string &out) {
  std::string ir;
  raw_string_ostream os(ir);
  mod.print(os, nullptr);
  os.flush();

  if (!path.empty()) {
    std::error_code ec;
    const std::filesystem::path outputDirectory =
        std::filesystem::path(path).parent_path();
    if (!outputDirectory.empty()) {
      std::filesystem::create_directories(outputDirectory, ec);
      if (ec) {
        std::cerr << "Failed to create output directory '"
                  << outputDirectory.string() << "': " << ec.message() << "\n";
        return false;
      }
    }

    ec.clear();
    raw_fd_ostream file(path, ec, sys::fs::OF_Text);
    if (ec) {
      std::cerr << "Failed to open " << path << ": " << ec.message() << "\n";
      return false;
    }
    file << ir;
  }

  if (out.empty())
    out = std::move(ir);

  return true;
}

void IRGen::preDecImportStmts(HIRNode *root, const std::string &outPath) {
  auto *block = root && root->kind == AST_BLOCK ? root->tryAs<HIRBlock>() : nullptr;
  if (!block || !block->stmts)
    return;

  for (auto stmt : *block->stmts) {
    if (stmt->kind != AST_IMPORT)
      continue;

    const std::string &importName = stmt->as<std::string>();
    const std::filesystem::path importedSource(importName);
    std::filesystem::path importedFilename = importedSource.filename();
    importedFilename.replace_extension(".ll");
    const std::filesystem::path outputDirectory =
        std::filesystem::path(outPath).parent_path();
    const std::string name = (outputDirectory / importedFilename).string();
    auto imported_mod = SA::HIR_SymbolTable::getMod(importName);
    if (imported_mod && imported_mod->hirNode) {
      std::string importedIr;
      codegen(imported_mod->hirNode, name, importedIr);
      irOut.push_back(name);
    }
  }
}

/* ===================== MAIN CODEGEN ===================== */

int IRGen::main(HIRNode *root, const std::string &ll_path,
                std::string &out_ir_str) {

  if (!setupTarget())
    return 1;

  preDecImportStmts(root, ll_path);
  emitGlobVar(root);
  fnHelper.emitFns(root);

  // verify
  std::string err;
  raw_string_ostream errOS(err);
  if (verifyModule(mod, &errOS)) {
    std::cerr << SA_BOLD SA_RED << "LLVM verify error: " << SA_RESET
              << errOS.str() << "\n";
  }

  if (!emitIR(ll_path, out_ir_str))
    return 1;

  return 0;
}

int codegen(HIRNode *root, const std::string &ll_path,
            std::string &out_ir_str) {
  IRGen irGen;
  return irGen.main(root, ll_path, out_ir_str);
}
