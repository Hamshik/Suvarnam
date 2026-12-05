#include "utils/error_handler/error_helper.h"

#include <locale.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <wchar.h>

#include "Scanner.h"
#include "frontend/lexer/keywords.h"
#include "middle-end/SymbolTable/SymbolTableInternal.hpp"
#include "utils/colors.h"
#include "utils/utf-8_lib/utf8/core.hpp"

extern SemanticSymTable *semanticSymbols;

static bool isIdentStart(unsigned char c) {
  return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool isIdentContinue(unsigned char c) {
  return isIdentStart(c) || (c >= '0' && c <= '9');
}

static void printKeyword(const char *text, size_t len) {
  const SA::Keyword *keyword = Scanner::findKeyword(text, len);

  /* Types are visually distinct from control-flow and declaration words. */
  const char *color = keyword->kind == SA::DATATYPE ? SA_TYPE : SA_BLUE;
  fprintf(stderr, "%s%.*s" SA_RESET, color, (int)len, text);
}

static bool isUserDefinedIdentifier(const char *text, size_t len) {
  if (!semanticSymbols)
    return false;

  const std::string name(text, len);
  if (semanticSymbols->structExists(name) == SUCCESS)
    return true;

  const SA::Type *type = semanticSymbols->lookup(name.c_str());
  return type && type->kind == SA::USER_DEFINED;
}

static void printIdentifierOrCall(const char *line, size_t start, size_t end,
                                  size_t len) {
  if (Scanner::findKeyword(line + start, end - start)) {
    printKeyword(line + start, end - start);
    return;
  }

  size_t next = end;
  while (next < len && (line[next] == ' ' || line[next] == '\t'))
    ++next;
  if (next < len && line[next] == '(')
    fprintf(stderr, SA_FUNCTION "%.*s" SA_RESET, (int)(end - start),
            line + start);
  else if (isUserDefinedIdentifier(line + start, end - start))
    fprintf(stderr, SA_TYPE "%.*s" SA_RESET, (int)(end - start), line + start);
  else if (next < len && line[next] == '{')
    fprintf(stderr, SA_TYPE "%.*s" SA_RESET, (int)(end - start), line + start);
  else
    fwrite(line + start, 1, end - start, stderr);
}

static size_t utf8CodepointLen(const char *text, size_t len,
                               uint32_t *codepoint) {
  if (len == 0)
    return 0;

  const char *it = text;
  const char *end = text + len;
  if (utf8::internal::validate_next(it, end, *codepoint) ==
      utf8::internal::UTF8_OK)
    return static_cast<size_t>(it - text);

  *codepoint = static_cast<unsigned char>(text[0]);
  return 1;
}

static size_t unicodeDisplayWidth(uint32_t cp) {
  static const char *locale = setlocale(LC_CTYPE, "");
  (void)locale;

  int width = wcwidth(static_cast<wint_t>(cp));
  return width > 0 ? static_cast<size_t>(width) : (width == 0 ? 0 : 1);
}

namespace SA {

void printSourcePadding(const char *source, size_t begin, size_t end) {
  for (size_t i = begin; i < end;) {
    if (source[i] == '\t') {
      fputc('\t', stderr);
      ++i;
      continue;
    }
    uint32_t cp = 0;
    size_t n = utf8CodepointLen(source + i, end - i, &cp);
    for (size_t width = unicodeDisplayWidth(cp); width > 0; --width)
      fputc(' ', stderr);
    i += n;
  }
}

size_t sourceDisplayWidth(const char *source, size_t begin, size_t end) {
  size_t width = 0;
  for (size_t i = begin; i < end;) {
    uint32_t cp = 0;
    size_t n = utf8CodepointLen(source + i, end - i, &cp);
    width += source[i] == '\t' ? 1 : unicodeDisplayWidth(cp);
    i += n;
  }
  return width;
}

void printHighlightedSourceLine(const char *line, size_t len) {
  for (size_t i = 0; i < len;) {
    if (i + 1 < len && line[i] == '\'' && line[i + 1] == '\'') {
      fwrite(line + i, 1, len - i, stderr);
      return;
    } else if (line[i] == '#') {
      size_t start = i++;
      while (i < len && isIdentContinue((unsigned char)line[i]))
        i++;
      printKeyword(line + start, i - start);
      continue;
    } else if (line[i] == '\"' || line[i] == '\'') {
      char quote = line[i];
      fprintf(stderr, SA_BLUE);
      fputc(line[i++], stderr);
      while (i < len) {
        fputc(line[i], stderr);
        if (line[i++] == '\\' && i < len)
          fputc(line[i++], stderr);
        else if (line[i - 1] == quote)
          break;
      }
      fprintf(stderr, SA_RESET);
      continue;
    } else if (!isIdentStart((unsigned char)line[i])) {
      fputc(line[i++], stderr);
      continue;
    }
    size_t start = i++;
    while (i < len && isIdentContinue((unsigned char)line[i]))
      i++;
    printIdentifierOrCall(line, start, i, len);
  }
}

} // namespace SA