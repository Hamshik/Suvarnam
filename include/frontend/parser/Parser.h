#pragma once

// Public parser types are generated from parser.yy by GNU Bison.
#include "ParserGenerated.h"

// Preserve the project's existing global Parser name while using Bison's
// namespaced C++ parser class internally.
class Parser : public yy::Parser {
public:
  using yy::Parser::Parser;
};
