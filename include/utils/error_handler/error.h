#pragma once

#include "shared/structs.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

namespace SA {
const char *errcMsg(errc_t);
const char *warncMsg(warnc_t);

/* Return a translated message for message_id, or NULL to use fallback.
   The returned string must remain valid until the next diagnostic is printed.
 */
typedef const char *(*MessageTranslator)(const char *message_id,
                                         const char *fallback, void *context);
void setMessageTranslator(MessageTranslator translator, void *context);
} // namespace SA

char *logfMsg(const char *, ...);
int digitsInt(int);
int startsWith(const char *, const char *);
char *readEntirePath(FILE *, size_t *);

void panicView(SA::Location loc, errc_t code, std::string_view detail);
void warnView(SA::Location loc, warnc_t code, std::string_view detail);
void syserrView(std::string_view context);
void syswarnView(std::string_view context);

inline void panic(SA::Location loc, errc_t code, const std::string& detail = "") {
  panicView(loc, code, detail);
}

inline void warn(SA::Location loc, warnc_t code, const std::string& detail) {
  warnView(loc, code, detail);
}

inline void syserr(const std::string& context) { syserrView(context); }

inline void syswarn(const std::string& context) {
  syswarnView(context);
}
