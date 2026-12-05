#pragma once

#include <stddef.h>

/* Source rendering helpers shared by errors and warnings. */
namespace SA {
void printHighlightedSourceLine(const char *line, size_t len);
void printSourcePadding(const char *source, size_t begin, size_t end);
size_t sourceDisplayWidth(const char *source, size_t begin, size_t end);
}