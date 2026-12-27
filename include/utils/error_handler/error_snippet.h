#pragma once

#include "shared/structs.h"

#include <cstddef>
#include <string_view>

namespace SA::diag {

void printHeader(std::string_view bold_color, std::string_view kind, int code);
void printSnippet(const SA::Location &loc, std::string_view bold_color,
                  std::string_view plain_color, std::string_view msg,
                  std::string_view detail);
void printLocation(std::string_view filename, size_t line, size_t col);
void printSys(std::string_view bold_color, std::string_view plain_color,
              std::string_view label, std::string_view ctx);

} // namespace SA::diag