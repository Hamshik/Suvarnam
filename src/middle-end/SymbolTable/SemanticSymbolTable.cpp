#include "SymbolTable/SymbolTable.hpp"
#include "SymbolTable/SymbolTableInternal.hpp"
#include "semantic/semantic.hpp"
#include "shared/enums.h"
#include "shared/nodes.h"
#include "shared/structs.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

extern std::vector<std::filesystem::path> importSources;

namespace {

void die_allocation(const char *what) {
  std::perror(what);
  std::exit(1);
}

SA::Type *cloneType(const SA::Type *type) {
  if (!type)
    return nullptr;
  if (type->kind == SA::USER_DEFINED) {
    if (!type->objType)
      return nullptr;
    return SA::currentArena().make<SA::Type>(type->objType, cloneType(type->inner));
  }
  auto *copy = SA::currentArena().make<SA::Type>(type->base, cloneType(type->inner));
  copy->size = type->size;
  copy->ismut = type->ismut;
  copy->isArrayPtr = type->isArrayPtr;
  return copy;
}

} // namespace

SemanticScopeRecord *SemanticSymTable::top() {
  if (!scope_) {
    scope_ = new SemanticScopeRecord();
  }
  return scope_;
}

SemanticSymbolRecord *SemanticSymTable::getTopScope(const char *name) {
  SemanticScopeRecord *global_scope = top();

  while (global_scope && global_scope->parent != nullptr) {
    global_scope = global_scope->parent;
  }

  if (global_scope) {
    auto found = global_scope->symbols.find(name);
    if (found != global_scope->symbols.end()) {
      return &found->second;
    }
  }

  return nullptr;
}

SemanticSymbolRecord *SemanticSymTable::findSym(const char *name) {
  for (SemanticScopeRecord *it = top(); it; it = it->parent) {
    auto found = it->symbols.find(name);
    if (found != it->symbols.end()) {
      return &found->second;
    }
  }
  return nullptr;
}

std::vector<SemanticTypeState> SemanticSymTable::snapshotTypes() const {
  std::vector<SemanticTypeState> snapshot;
  for (SemanticScopeRecord *scope = scope_; scope; scope = scope->parent) {
    snapshot.reserve(snapshot.size() + scope->symbols.size());
    for (const auto &[name, symbol] : scope->symbols) {
      (void)name;
      snapshot.push_back({const_cast<SemanticSymbolRecord *>(&symbol),
                          cloneType(symbol.type), symbol.isAny});
    }
  }
  return snapshot;
}

void SemanticSymTable::restoreTypes(
    const std::vector<SemanticTypeState> &snapshot) {
  for (const SemanticTypeState &state : snapshot) {
    if (state.symbol)
      state.symbol->type = cloneType(state.type);
  }
}

SA::Type *SemanticSymTable::lookup(const char *name) {
  SemanticSymbolRecord *symbol = findSym(name);
  return symbol ? symbol->type : nullptr;
}

SemanticScopeRecord *SemanticSymTable::getGlobScope() {
  SemanticScopeRecord *scope = top();
  while (scope && scope->parent != nullptr) {
    scope = scope->parent;
  }
  return scope;
}

bool SemanticSymTable::declare(const char *name, bool *isglobal, SA::Type *type,
                               ASTNode *node, bool is_mutable) {
  SemanticScopeRecord *scope = *isglobal ? getGlobScope() : top();
  auto [it, inserted] = scope->symbols.try_emplace(name);

  if (!inserted) {
    return false;
  }

  it->second.type = type;
  it->second.isAny =
      (type && type->kind == SA::PRIMITIVE && type->base == ANY) ||
      (node && node->type && node->type->kind == SA::PRIMITIVE &&
       node->type->base == ANY);
  it->second.max_type = type->kind == SA::PRIMITIVE ? type->base : UNKNOWN;
  it->second.last_maxed_type = UNKNOWN;
  it->second.is_mutable = is_mutable;
  it->second.is_used = false;
  it->second.node_ptr = node;
  it->second.isGlobal = *isglobal;
  return true;
}

exitcode_t SemanticSymTable::exists(ASTNode *n) {
  if (n->kind != AST_VAR)
    return NOT_DECLARED;

  const std::string &varName = n->as<std::string>();
  SemanticSymbolRecord *symbol =
      n->isglobal ? getTopScope(varName.c_str()) : findSym(varName.c_str());
  if (!symbol) {
    if (n->isglobal && findSym(varName.c_str())) {
      return NOT_DEC_AT_GLOB_SCOPE;
    }
    return NOT_DECLARED;
  }

  if (symbol->isGlobal != n->isglobal)
    return NOT_DEC_AT_GLOB_SCOPE;

  if (symbol->type->kind != n->type->kind)
    return TYPE_MISMATCH;

  if (symbol->type->kind == SA::USER_DEFINED &&
      n->type->kind == SA::USER_DEFINED) {
    if (!symbol->type->objType || !n->type->objType ||
        !structExists(*symbol->type->objType))
      return NOT_DECLARED;
    if (*symbol->type->objType != *n->type->objType)
      return TYPE_MISMATCH;
    return SUCCESS;
  } else if (symbol->type->kind != n->type->kind) {
    return TYPE_MISMATCH;
  }

  if (symbol->type != n->type && !(Semantic::isNumeric(symbol->type->base) &&
                                   Semantic::isNumeric(n->type->base))) {
    return TYPE_MISMATCH;
  }

  if (n->type->base == PTR && symbol->type->inner != n->type->inner &&
      !(Semantic::isNumeric(symbol->type->base) &&
        Semantic::isNumeric(n->type->base))) {
    return TYPE_MISMATCH;
  }

  return SUCCESS;
}

exitcode_t SemanticSymTable::assignCheck(const char *name, bool isglobal,
                                         DataTypes rhs_type,
                                         DataTypes rhs_sub_type) {
  SemanticSymbolRecord *symbol = isglobal ? getTopScope(name) : findSym(name);
  if (!symbol) {
    return NOT_DECLARED;
  }

  if (rhs_type != UNKNOWN && symbol->type->base != rhs_type &&
      !Semantic::isNumeric(rhs_type) &&
      !Semantic::isNumeric(symbol->type->base))
    return TYPE_MISMATCH;

  if (rhs_type == PTR && (symbol->type->base != rhs_sub_type))
    return TYPE_MISMATCH;

  if (!symbol->is_mutable)
    return IMMUTABLE_TYPING;

  return SUCCESS;
}

bool SemanticSymTable::isMut(const char *name) {
  SemanticSymbolRecord *symbol = findSym(name);
  return symbol ? symbol->is_mutable : false;
}

void SemanticSymTable::push() {
  auto *scope = new SemanticScopeRecord();
  scope->parent = top();
  scope_ = scope;
}

void SemanticSymTable::pop() {
  SemanticScopeRecord *t = top();
  if (!t->parent) {
    t->symbols.clear();
    return;
  }

  scope_ = t->parent;
  delete t;
}

void SemanticSymTable::clearSym() { top()->symbols.clear(); }

bool SemanticSymTable::fnDeclare(ASTNode *node_ptr) {
  return fnDeclareAs(node_ptr, node_ptr->as<ASTFnDef>().name.c_str());
}

bool SemanticSymTable::fnDeclareAs(ASTNode *node_ptr, const char *name) {
  if (fns.find(name) != fns.end()) {
    return false;
  }

  std::unique_ptr<FnSymbol> fn(new (std::nothrow) FnSymbol{});
  if (!fn) {
    die_allocation("new");
  }

  fn->name = strdup(name);
  if (!fn->name) {
    die_allocation("strdup");
  }
  const auto &fn_def = node_ptr->as<ASTFnDef>();
  fn->paramCount = static_cast<int>(fn_def.params.size());
  fn->params = fn->paramCount
                   ? static_cast<SA::Param *>(calloc(fn->paramCount, sizeof(SA::Param)))
                   : nullptr;
  for (int i = 0; i < fn->paramCount; ++i)
    fn->params[i] = fn_def.params.at(i);
  fn->ret = node_ptr->type;
  fn->isReturned = false;
  fn->node_ptr = node_ptr;

  fns.emplace(name, std::move(fn));
  return true;
}

FnSymbol *SemanticSymTable::fnFind(const char *name) {
  auto found = fns.find(name);
  return found == fns.end() ? nullptr : found->second.get();
}

void SemanticSymTable::clearFns() {
  for (auto &entry : fns) {
    free((void *)entry.second->name);
  }
  fns.clear();
}

DataTypes SemanticSymTable::updateType(const char *name, DataTypes want) {
  SemanticSymbolRecord *symbol = findSym(name);
  if (!symbol) {
    return UNKNOWN;
  }

  symbol->type->base = want;
  return symbol->type->base;
}
