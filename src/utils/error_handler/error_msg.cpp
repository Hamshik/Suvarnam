#include "shared/enums.h"
#include "utils/error_handler/error.h"

#include <cstdarg>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

namespace SA {

namespace {

MessageTranslator g_message_translator = nullptr;
void *g_message_translator_context = nullptr;

constexpr std::string_view errMsgEng(errc_t code) {
  switch (code) {
    case LEX_UNKNOWN_CHAR: return "unknown character";
    case LEX_INVALID_ESCAPE: return "invalid escape sequence";
    case LEX_UNCLOSED_COMMENT: return "unterminated block comment";
    case PARSE_SYNTAX: return "syntax error";
    case PARSE_MISSING_SEMI: return "missing semicolon after statement";
    case PARSE_UNCLOSED_PAREN: return "missing closing parenthesis";
    case PARSE_UNCLOSED_BRACE: return "missing closing brace";
    case PARSE_UNCLOSED_BRACKET: return "missing closing bracket";
    case PARSE_INVALID_IMPORT: return "invalid import statement";
    case PARSE_IMPORT_NOT_TOP: return "import statement must be at the top level";
    case PARSE_INVALID_ARRAY_SIZE: return "invalid array size or number is too large";

    case SEM_VAR_UNDECL: return "variable not declared";
    case SEM_NUMOP_NEEDS_NUM: return "numeric operator needs numeric operands";
    case SEM_UNARY_NEEDS_NUM: return "unary operator expects numeric operand";
    case SEM_ASSIGN_TARGET_NOT_VAR: return "assignment target must be a variable";
    case SEM_VAR_REDECL: return "redeclaration of variable";
    case SEM_ASSIGN_TYPE_MISMATCH: return "type mismatch in assignment";
    case SEM_ASSIGN_IMMUTABLE: return "cannot assign to immutable variable";
    case SEM_CALL_UNDEF_FN: return "call to undefined function";
    case SEM_ARGC_MISMATCH: return "argument count mismatch";
    case SEM_ARG_TYPE_MISMATCH: return "argument type mismatch";
    case SEM_RETURN_TYPE_MISMATCH: return "return type mismatch";
    case SEM_IMPORT_FILE_NOT_FOUND: return "import file not found";
    case SEM_LIST_SIZE_MISMATCH: return "list literal size does not match expected size";
    case SEM_INDEX_NOT_ARRAY: return "indexing non-array type";
    case SEM_INDEX_NOT_INT: return "array index must be an integer";
    case INTERNAL_ERROR: return "internal error";
    case SEM_OTHER_ERROR: return "semantic error";

    case INVAILD_UTF8_CHAR: return "a character literal must contain exactly one Unicode code point";
    case RET_NOT_DECLARED: return "return value is not declared in a function";
    case NUM_LITERAL_UNSUPPORTED: return "numeric literal is not supported in this context";

    default: return "?error?";
  }
}

constexpr std::string_view warnMsgEng(warnc_t code) {
  switch (code) {
    case SEM_VAR_SHADOW: return "variable shadows another variable";
    case SEM_UNUSED_VAR: return "unused variable";
    case SEM_UNUSED_FN: return "unused function";
    case SEM_TYPE_WIDENED: return "type widened to fit literal";
    default: return "warning";
  }
}

const char *translatedMsg(std::string_view kind, int code, std::string_view fallback) {
  if (!g_message_translator)
    return fallback.data(); // safe only if all enum strings above are NUL-terminated literals

  const std::string id = std::format("{}.SA{:04d}", kind, code);
  const std::string fallback_str(fallback);
  const char *translation =
      g_message_translator(id.c_str(), fallback_str.c_str(), g_message_translator_context);
  return translation ? translation : std::move(fallback_str.c_str());
}

} // namespace

void setMessageTranslator(MessageTranslator translator, void *context) {
  g_message_translator = translator;
  g_message_translator_context = context;
}

const char *errcMsg(errc_t code) {
  return translatedMsg("error", static_cast<int>(code), errMsgEng(code));
}

const char *warncMsg(warnc_t code) {
  return translatedMsg("warning", static_cast<int>(code), warnMsgEng(code));
}

} // namespace SA

// Keep C ABI if external callers still expect a malloc/calloc-owned buffer;
// prefer std::format in C++ diagnostic code.
char *logfMsg(const char *fmt, ...) {
  if (!fmt)
    return nullptr;

  va_list ap;
  va_start(ap, fmt);
  va_list ap_copy;
  va_copy(ap_copy, ap);

  const int n = std::vsnprintf(nullptr, 0, fmt, ap);
  va_end(ap);
  if (n < 0) {
    va_end(ap_copy);
    return nullptr;
  }

  std::string buf(static_cast<size_t>(n), '\0');
  std::vsnprintf(buf.data(), buf.size() + 1, fmt, ap_copy);
  va_end(ap_copy);

  return std::move(buf.data());
}

int digitsInt(int v) {
  int d = 1;
  while (v >= 10) {
    v /= 10;
    ++d;
  }
  return d;
}

int startsWith(const char *s, const char *prefix) {
  if (!s || !prefix)
    return 0;
  return std::string_view(s).starts_with(prefix) ? 1 : 0;
}