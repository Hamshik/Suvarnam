#include "utils/error_handler/error.h"
#include "shared/structs.h"
#include "utils/colors.h"
#include "utils/error_handler/error_helper.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unordered_set>

size_t err_no = 0;
size_t warn_no = 0;
bool isError = false;
bool isWarning = false;
bool error_fatal = true;

namespace {

constexpr size_t kMaxDisplayedErrors = 10;
bool suppressedNoticePrinted = false;

std::unordered_set<std::string> reportedErrors;

const char *resolveFilename(const SA::Location &loc) {
  if (loc.filename && *loc.filename)
    return loc.filename;
  if (file && file->filename && *file->filename)
    return file->filename;
  return "<input>";
}

char *loadSource(const SA::Location &loc, size_t *out_len) {
  *out_len = 0;
  const char *path = (loc.filename && *loc.filename)
                         ? loc.filename
                         : ((file && file->filename) ? file->filename : nullptr);

  if (path) {
    FILE *fp = fopen(path, "rb");
    if (fp) {
      char *buf = readEntirePath(fp, out_len);
      fclose(fp);
      if (buf)
        return buf;
    }
  }

  if (file && file->source) {
    long prev = ftell(file->source);
    if (prev >= 0)
      rewind(file->source);
    char *buf = readEntirePath(file->source, out_len);
    if (prev >= 0)
      fseek(file->source, prev, SEEK_SET);
    return buf;
  }

  return nullptr;
}

void printHeader(const char *bold_color, const char *plain_color,
                  const char *kind, int code) {
  (void)plain_color;
  fprintf(stderr, "  %s%s" SA_RESET " " SA_DIM "[SA%04d]" SA_RESET,
          bold_color, kind, code);
  fputc('\n', stderr);
}

void printGutter(int ln_width, int line_num, bool with_trailing_space) {
  const char *tail = with_trailing_space ? " " : "";
  if (line_num > 0) {
    fprintf(stderr, SA_DIM " %*d " SA_BORDER "│" SA_RESET "%s",
            ln_width, line_num, tail);
  } else {
    fprintf(stderr, SA_DIM " %*s " SA_BORDER "│" SA_RESET "%s",
            ln_width, "", tail);
  }
}

void printSnippet(const SA::Location &loc, const char *bold_color,
                   const char *plain_color, const char *msg,
                   const char *detail) {
  const char *filename = resolveFilename(loc);
  size_t src_len = 0;
  char *src = loadSource(loc, &src_len);

  if (!src || src_len == 0) {
    free(src);
    fprintf(stderr, "  " SA_LOCATION "→" SA_RESET " " SA_DIM "%s:" SA_RESET
                    SA_LOCATION "%zu:%zu" SA_RESET "\n",
            filename, loc.firstLn, loc.firstCol);
    return;
  }

  size_t pos = loc.firstPos;
  size_t line = loc.firstLn;
  size_t col = loc.firstCol;

  if (pos >= src_len) {
    pos = src_len - 1;
    while (pos > 0 && (src[pos] == '\n' || src[pos] == '\r'))
      --pos;
    line = 1;
    col = 1;
    for (size_t i = 0; i < pos; ++i) {
      if (src[i] == '\n') {
        ++line;
        col = 1;
      } else {
        ++col;
      }
    }
    ++col;
  }

  fprintf(stderr, "  " SA_LOCATION "→" SA_RESET " " SA_DIM "%s:" SA_RESET
                  SA_LOCATION "%zu:%zu" SA_RESET "\n",
          filename, line, col);

  size_t line_start = pos;
  while (line_start > 0 && src[line_start - 1] != '\n')
    --line_start;

  size_t line_end = pos;
  while (line_end < src_len && src[line_end] != '\n' && src[line_end] != '\0')
    ++line_end;

  if (loc.firstPos >= src_len)
    pos = line_end;

  int ln_width = digitsInt((int)line);

  printGutter(ln_width, -1, false);
  fputc('\n', stderr);

  printGutter(ln_width, (int)line, true);
  SA::printHighlightedSourceLine(src + line_start, line_end - line_start);
  fputc('\n', stderr);

  size_t span_end = pos + 1;
  if (loc.lastPos >= pos && loc.lastPos < line_end)
    span_end = loc.lastPos + 1;

  size_t span_width = SA::sourceDisplayWidth(src, pos, span_end);
  if (span_width == 0)
    span_width = 1;

  printGutter(ln_width, -1, true);
  SA::printSourcePadding(src, line_start, pos);
  fprintf(stderr, "%s▲", bold_color);
  for (size_t i = 1; i < span_width; ++i)
    fputs("─", stderr);
  fprintf(stderr, SA_RESET "\n");

  if ((msg && *msg) || (detail && *detail)) {
    printGutter(ln_width, -1, true);
    SA::printSourcePadding(src, line_start, pos);

    fprintf(stderr, "%s╰─ " SA_RESET, bold_color);
    if (msg && *msg) 
      fprintf(stderr, "%s" SA_BOLD "%s" SA_RESET, bold_color, msg);
    
    if (detail && *detail && !startsWith(detail, msg ? msg : "")) 
      fprintf(stderr, " %s%s" SA_RESET, plain_color, detail);

    fputc('\n', stderr);
  }

  fputc('\n', stderr);

  free(src);
}

void printSys(const char *bold_color, const char *plain_color,
               const char *label, const char *ctx) {
  int saved_errno = errno;
  fprintf(stderr, "Suvarnam: %s%s" SA_RESET ": %s%s" SA_RESET "\n",
          bold_color, label, plain_color,
          (ctx && *ctx) ? ctx : "unknown");
  if (saved_errno != 0)
    fprintf(stderr, SA_DIM "  = note: %s\n" SA_RESET, strerror(saved_errno));
}

} // namespace

void panic(SA::Location loc, errc_t code, const char *detail) {
  std::string key = resolveFilename(loc);
  key += ':' + std::to_string(loc.firstLn) + ':' +
         std::to_string(loc.firstCol) + ':' +
         std::to_string(loc.firstPos) + ':' + std::to_string((int)code) + ':';
  if (detail)
    key += detail;
  if (!reportedErrors.insert(std::move(key)).second)
    return;

  const char *msg = SA::errcMsg(code);
  isError = true;
  ++err_no;
  if (err_no <= kMaxDisplayedErrors) {
    printHeader(SA_BOLD SA_RED, SA_RED, "error", code);
    printSnippet(loc, SA_BOLD SA_RED, SA_RED, msg, detail);
  } else if (!suppressedNoticePrinted) {
    suppressedNoticePrinted = true;
    fprintf(stderr,
            SA_DIM "  ... further error details suppressed (showing first %zu)\n" SA_RESET,
            kMaxDisplayedErrors);
  }
  if (error_fatal)
    exit(EXIT_FAILURE);
}

void warn(SA::Location loc, warnc_t code, const char *detail) {
  const char *msg = SA::warncMsg(code);
  isWarning = true;
  ++warn_no;
  printHeader(SA_BOLD SA_YELLOW, SA_YELLOW, "warning", (int)code);
  printSnippet(loc, SA_BOLD SA_YELLOW, SA_YELLOW, msg, detail);
}

void syserr(const char *context) {
  isError = true;
  ++err_no;
  printSys(SA_BOLD SA_RED, SA_RED, "fatal error", context);
  exit(EXIT_FAILURE);
}

void syswarn(const char *context) {
  isWarning = true;
  ++warn_no;
  printSys(SA_BOLD SA_YELLOW, SA_YELLOW, "system warning", context);
}
