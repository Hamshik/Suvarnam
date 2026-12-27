#include "utils/error_handler/error_snippet.h"

#include "shared/structs.h"
#include "utils/colors.h"
#include "utils/error_handler/error.h"
#include "utils/error_handler/error_helper.h"

#include <cstdio>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace SA::diag {

namespace {

constexpr size_t kFlippedConnectorCols = 3; // " ─╯"

struct SnippetSpan {
  size_t line = 1;
  size_t col = 1;
  size_t line_start = 0;
  size_t line_end = 0;
  size_t caret_pos = 0;
  size_t span_width = 1;
};

void writeView(std::string_view sv) {
  if (!sv.empty())
    std::fwrite(sv.data(), 1, sv.size(), stderr);
}

void writeColored(std::string_view color, std::string_view text) {
  writeView(color);
  writeView(text);
  writeView(SA_RESET);
}

std::string_view sourcePath(const SA::Location &loc) {
  if (loc.filename && *loc.filename)
    return loc.filename;
  if (file && file->filename && *file->filename)
    return file->filename;
  return {};
}

std::optional<std::string> readFile(std::string_view path) {
  std::ifstream in{std::string(path), std::ios::binary | std::ios::ate};
  if (!in)
    return std::nullopt;

  const auto size = in.tellg();
  if (size < 0)
    return std::nullopt;

  std::string buf(static_cast<size_t>(size), '\0');
  in.seekg(0);
  return in.read(buf.data(), size) ? std::optional{std::move(buf)} : std::nullopt;
}

std::optional<std::string> readStream(FILE *fp) {
  if (!fp)
    return std::nullopt;

  const long saved = std::ftell(fp);
  if (std::fseek(fp, 0, SEEK_END) != 0)
    return std::nullopt;

  const long end_pos = std::ftell(fp);
  if (end_pos < 0) {
    if (saved >= 0)
      std::fseek(fp, saved, SEEK_SET);
    return std::nullopt;
  }

  std::rewind(fp);
  std::string buf(static_cast<size_t>(end_pos), '\0');
  buf.resize(std::fread(buf.data(), 1, buf.size(), fp));
  if (saved >= 0)
    std::fseek(fp, saved, SEEK_SET);
  return buf;
}

std::optional<std::string> loadSource(const SA::Location &loc) {
  if (const auto path = sourcePath(loc); !path.empty()) {
    if (auto content = readFile(path))
      return content;
  }
  return (file && file->source) ? readStream(file->source) : std::nullopt;
}

void printGutter(int ln_width, int line_num, bool trailing_space) {
  const std::string num =
      (line_num > 0) ? std::format(" {:>{}} ", line_num, ln_width)
                     : std::format(" {:>{}} ", "", ln_width);
  writeColored(SA_DIM, num);
  writeColored(SA_BORDER, "│");
  if (trailing_space)
    std::fputc(' ', stderr);
}

SnippetSpan computeSpan(std::string_view src, const SA::Location &loc) {
  SnippetSpan out{};
  size_t pos = loc.firstPos;
  out.line = loc.firstLn;
  out.col = loc.firstCol;

  if (pos >= src.size()) {
    pos = src.size() - 1;
    while (pos > 0 && (src[pos] == '\n' || src[pos] == '\r'))
      --pos;

    out.line = 1;
    out.col = 1;
    for (size_t i = 0; i < pos; ++i) {
      if (src[i] == '\n') {
        ++out.line;
        out.col = 1;
      } else {
        ++out.col;
      }
    }
    ++out.col;
  }

  out.line_start = pos;
  while (out.line_start > 0 && src[out.line_start - 1] != '\n')
    --out.line_start;

  out.line_end = pos;
  while (out.line_end < src.size() && src[out.line_end] != '\n' &&
         src[out.line_end] != '\0')
    ++out.line_end;

  out.caret_pos = (loc.firstPos >= src.size()) ? out.line_end : pos;

  size_t span_end = out.caret_pos + 1;
  if (loc.lastPos >= out.caret_pos && loc.lastPos < out.line_end)
    span_end = loc.lastPos + 1;

  out.span_width = SA::sourceDisplayWidth(src.data(), out.caret_pos, span_end);
  if (out.span_width == 0)
    out.span_width = 1;
  return out;
}

std::string buildLabel(std::string_view msg, std::string_view detail) {
  if (!msg.empty() && !detail.empty())
    return detail.starts_with(msg) ? std::string(detail)
                                    : std::format("{}: {}", msg, detail);
  return std::string(!detail.empty() ? detail : msg);
}

void printCaret(std::string_view src, const SnippetSpan &span, int ln_width,
                std::string_view bold_color) {
  printGutter(ln_width, -1, true);
  SA::printSourcePadding(src.data(), span.line_start, span.caret_pos);

  std::string underline = "▲";
  underline.append(span.span_width > 1 ? span.span_width - 1 : 0, ' ');
  // Replace trailing spaces with box-drawing dashes to keep UTF-8 clean.
  std::string marks = "▲";
  for (size_t i = 1; i < span.span_width; ++i)
    marks += "─";
  writeColored(bold_color, marks);
  std::fputc('\n', stderr);
}

void printLabel(std::string_view src, const SnippetSpan &span, int ln_width,
                std::string_view bold_color, std::string_view plain_color,
                std::string_view label) {
  if (label.empty())
    return;

  const size_t caret_col =
      SA::sourceDisplayWidth(src.data(), span.line_start, span.caret_pos);
  const size_t label_cols =
      SA::sourceDisplayWidth(label.data(), 0, label.size());

  printGutter(ln_width, -1, true);
  if (caret_col >= label_cols + kFlippedConnectorCols) {
    writeView(std::string(caret_col - (label_cols + kFlippedConnectorCols), ' '));
    writeColored(plain_color, label);
    std::fputc(' ', stderr);
    writeColored(bold_color, "─╯");
    std::fputc('\n', stderr);
    return;
  }

  SA::printSourcePadding(src.data(), span.line_start, span.caret_pos);
  writeColored(bold_color, "╰─ ");
  writeColored(std::format("{}{}", bold_color, SA_BOLD), label);
  std::fputc('\n', stderr);
}

} // namespace

void printHeader(std::string_view bold_color, std::string_view kind, int code) {
  writeView("  ");
  writeColored(bold_color, kind);
  writeView(" ");
  writeColored(SA_DIM, std::format("[SA{:04d}]", code));
  std::fputc('\n', stderr);
}

void printSnippet(const SA::Location &loc, std::string_view bold_color,
                  std::string_view plain_color, std::string_view msg,
                  std::string_view detail) {
  const auto path = sourcePath(loc);
  const std::string_view filename = path.empty() ? "<input>" : path;
  const auto src = loadSource(loc);

  if (!src || src->empty()) {
    printLocation(filename, loc.firstLn, loc.firstCol);
    return;
  }

  const SnippetSpan span = computeSpan(*src, loc);
  const int ln_width = digitsInt(static_cast<int>(span.line));

  printLocation(filename, span.line, span.col);
  printGutter(ln_width, -1, false);
  std::fputc('\n', stderr);

  printGutter(ln_width, static_cast<int>(span.line), true);
  SA::printHighlightedSourceLine(src->data() + span.line_start,
                                 span.line_end - span.line_start);
  std::fputc('\n', stderr);

  printCaret(*src, span, ln_width, bold_color);
  printLabel(*src, span, ln_width, bold_color, plain_color,
             buildLabel(msg, detail));
  std::fputc('\n', stderr);
}

void printLocation(std::string_view filename, size_t line, size_t col) {
  writeView("  ");
  writeColored(SA_LOCATION, "→");
  writeView(" ");
  writeColored(SA_DIM, std::format("{}:", filename));
  writeColored(SA_LOCATION, std::format("{}:{}", line, col));
  std::fputc('\n', stderr);
}

void printSys(std::string_view bold_color, std::string_view plain_color,
              std::string_view label, std::string_view ctx) {
  const int saved_errno = errno;
  writeView("Suvarnam: ");
  writeColored(bold_color, label);
  writeView(": ");
  writeColored(plain_color, ctx.empty() ? "unknown" : ctx);
  std::fputc('\n', stderr);

  if (saved_errno != 0) {
    writeColored(SA_DIM,
                 std::format("  = note: {}\n", std::strerror(saved_errno)));
  }
}

} // namespace SA::diag