#include "cmd-exec/cmd-exec.hpp"
#include "HIRGen/HIRGen.hpp"
#include "linker.hpp"
#include "semantic/import.hpp"
#include "semantic/semantic.hpp"
#include "shared/structs.h"
#include "utils/colors.h"
#include "utils/error_handler/error.h"

#include <print>
#include <memory>
#include <string>
#include <vector>

extern std::vector<std::string> irOut;
SemanticSymTable *semanticSymbols = nullptr;

int compileAndExecute(ASTNode *root, const Options *options,
                      Importer *importer) {
  std::unique_ptr<Importer> importerOwner(importer);
  error_fatal = false;

  SA::CompilerContext *context = importer->getCtx();
  SA::ArenaScope arenaScope(context->arena);
  semanticSymbols = &context->sym;
  context->semantic.main(root);
  error_fatal = true;
  std::string irText;

  Semantic::checkErr();

  HIRGenerator *hirGenerator = new HIRGenerator(context);
  HIRNode *mastRoot = hirGenerator->generateModule(root);
  delete hirGenerator;

  if (isError)
    return -1;

  irOut.clear();
  if (options->emitDesugaredSource) {
    const bool emitted =
        writeDesugaredSource(mastRoot, options->desugaredSourcePath);
    ast_free(root);
    if (emitted) {
      std::println(SA_GREEN "SUCESS: Desuggering the source code" SA_RESET);
      return 0;
    }
    syserr("ERROR: Desugering the source code");
    return 1;
  }

  const std::string mainIrPath =
      (options->emitIr && !options->irOutputPath.empty())
          ? options->irOutputPath
          : "/tmp/suvarnam_/main.ll";

  if (codegen(mastRoot, mainIrPath, irText) == EXIT_FAILURE) {
    printf("Codegen is exited with 1");
    return 1;
  }

  std::println(SA_GREEN "SUCCESS: Code generation succeeded" SA_RESET);

  ast_free(root);

  return compileAndLink(mainIrPath, options->binOutputPath, options->emitIr);
}
