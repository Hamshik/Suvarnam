// src/frontend/parser/parser_includes.h
#ifndef PARSER_INCLUDES_H
#define PARSER_INCLUDES_H

#include <string.h>

#include "parser/parser_helpers.h"
#include "shared/structs.h"
#include "ast/ast.h"

#ifndef null
#define null(ty) static_cast<ty>(nullptr)
#endif

extern bool emitDesugaredSource;

#endif
