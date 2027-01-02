#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "cmd-exec/cmd-exec.hpp"
#include "semantic/import.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"
#include "utils/error_handler/error.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <vector>

extern std::vector<std::filesystem::path> importSources;

namespace {

void die_allocation(const char *what) {
  std::perror(what);
  std::exit(1);
}

} // namespace

ASTMod *SemanticSymTable::getMod(const char *path) {
  auto found = mod.find(path);
  return found == mod.end() ? nullptr : found->second.get();
}

ASTMod *SemanticSymTable::loadMod(char *requested_path,
                                  const char *importer_file_path,
                                  bool &already_imported) {
  already_imported = false;
  std::vector<fs::path> *import_vec = new std::vector<fs::path>{
      fs::path(requested_path), fs::path(importer_file_path)};
  for(auto i : importSources)
    import_vec->push_back(i);
  fs::path parent_path =
      importer_file_path ? fs::path(importer_file_path) : fs::current_path();

  auto resolved_opt = importer->resolve(requested_path, parent_path);
  if (!resolved_opt &&
      std::string(requested_path).substr(strlen(requested_path) - 2) != ".sa") {
    resolved_opt =
        importer->resolve(std::string(requested_path) + ".sa", parent_path);
  }

  if (!resolved_opt) {
    panic((SA::Location){0}, SEM_IMPORT_FILE_NOT_FOUND, requested_path);
    return nullptr;
  }

  std::string canonical_path = resolved_opt->string();

  ASTMod *existing = getMod(canonical_path.c_str());
  if (existing) {
    if (existing->state == MOD_LOADING) {
      panic((SA::Location){0}, SEM_IMPORT_FILE_NOT_FOUND,
            canonical_path.c_str());
      return nullptr;
    }
    already_imported = true;
    return existing;
  }

  std::unique_ptr<ASTMod> module(new (std::nothrow) ASTMod{});
  if (!module) {
    die_allocation("new");
  }

  module->path = strdup(canonical_path.c_str());
  if (!module->path) {
    die_allocation("strdup");
  }
  module->state = MOD_LOADING;

  ASTMod *raw = module.get();
  mod.emplace(canonical_path, std::move(module));

  FILE *source = fopen(canonical_path.c_str(), "r");
  if (!source) {
    panic((SA::Location){0}, SEM_IMPORT_FILE_NOT_FOUND, canonical_path);
    return nullptr;
  }

  FILE *previous_source = file ? file->source : nullptr;
  std::string* previous_filename = file ? file->filename : nullptr;
  if (file) {
    file->source = source;
    file->filename = SA::currentArena().make<std::string>(raw->path);
  }

  Importer* parser = new Importer(source, importer->getCtx());
  parser->updatePaths(importer->getIncludePaths());

  raw->ast = parser->parseFile();
  raw->parsed = !isError;

  if (file) {
    file->source = previous_source;
    file->filename = previous_filename;
  }
  fclose(source);

  raw->state = MOD_LOADED;


  return raw;
}
