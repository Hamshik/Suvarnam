// src/frontend/parser/parser_includes.h
#ifndef PARSER_INCLUDES_H
#define PARSER_INCLUDES_H

#include <string.h>

#include "parser/parser_helpers.h"
#include "shared/structs.h"
#include "ast/ast.h"
#include "utils/error_handler/error.h"
#define parserErr(dst, loc, msg) (dst) = nullptr; panic((loc), PARSE_SYNTAX, (msg))

extern bool emitDesugaredSource;

#endif
