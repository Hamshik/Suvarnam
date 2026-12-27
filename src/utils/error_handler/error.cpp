#include "utils/error_handler/error.h"

#include "shared/structs.h"
#include "utils/colors.h"
#include "utils/error_handler/error_snippet.h"

#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <unordered_set>

size_t err_no = 0;
size_t warn_no = 0;
bool isError = false;
bool isWarning = false;
bool error_fatal = true;

namespace {

constexpr size_t kMaxDisplayedErrors = 10;
bool g_suppressed_notice_printed = false;
std::unordered_set<std::string> g_reported_errors;

std::string_view resolveName(const SA::Location &loc) {
  if (loc.filename && *loc.filename)
    return loc.filename;
  if (file && file->filename && *file->filename)
    return file->filename;
  return "<input>";
}

std::string errorKey(const SA::Location &loc, errc_t code,
                     std::string_view detail) {
  return std::format("{}:{}:{}:{}:{}:{}", resolveName(loc), loc.firstLn,
                     loc.firstCol, loc.firstPos, static_cast<int>(code),
                     detail);
}

void emitDiagnostic(std::string_view kind, int code, std::string_view bold,
                    std::string_view plain, const SA::Location &loc,
                    std::string_view msg, std::string_view detail) {
  SA::diag::printHeader(bold, kind, code);
  SA::diag::printSnippet(loc, bold, plain, msg, detail);
}

} // namespace

void panicView(SA::Location loc, errc_t code, std::string_view detail) {
  if (!g_reported_errors.insert(errorKey(loc, code, detail)).second)
    return;

  const char *raw_msg = SA::errcMsg(code);
  const std::string_view msg = raw_msg ? raw_msg : "";

  isError = true;
  ++err_no;

  if (err_no <= kMaxDisplayedErrors) {
    emitDiagnostic("error", code, SA_BOLD SA_RED, SA_RED, loc, msg, detail);
  } else if (!g_suppressed_notice_printed) {
    g_suppressed_notice_printed = true;
    const std::string notice = std::format(
        "  ... further error details suppressed (showing first {})\n",
        kMaxDisplayedErrors);
    std::fwrite(notice.data(), 1, notice.size(), stderr);
  }

  if (error_fatal)
    std::exit(EXIT_FAILURE);
}

void warnView(SA::Location loc, warnc_t code, std::string_view detail) {
  const char *raw_msg = SA::warncMsg(code);
  const std::string_view msg = raw_msg ? raw_msg : "";
  isWarning = true;
  ++warn_no;
  emitDiagnostic("warning", static_cast<int>(code), SA_BOLD SA_YELLOW,
                 SA_YELLOW, loc, msg, detail);
}

void syserrView(std::string_view context) {
  isError = true;
  ++err_no;
  SA::diag::printSys(SA_BOLD SA_RED, SA_RED, "fatal error", context);
  std::exit(EXIT_FAILURE);
}

void syswarnView(std::string_view context) {
  isWarning = true;
  ++warn_no;
  SA::diag::printSys(SA_BOLD SA_YELLOW, SA_YELLOW, "system warning", context);
}

void panic(SA::Location loc, errc_t code, const char *detail) {
  panicView(loc, code, detail ? detail : "");
}

void warn(SA::Location loc, warnc_t code, const char *detail) {
  warnView(loc, code, detail ? detail : "");
}

void syserr(const char *context) {
  syserrView(context ? context : "");
}

void syswarn(const char *context) {
  syswarnView(context ? context : "");
}