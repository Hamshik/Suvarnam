#pragma once

#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
#include "shared/structs.h"

namespace SA {
const char *errcMsg(errc_t);
const char *warncMsg(warnc_t);

/* Return a translated message for message_id, or NULL to use fallback.
   The returned string must remain valid until the next diagnostic is printed. */
typedef const char *(*MessageTranslator)(const char *message_id,
                                         const char *fallback,
                                         void *context);
void setMessageTranslator(MessageTranslator translator, void *context);
}

char *logfMsg(const char *, ...);
int digitsInt(int);
int startsWith(const char *, const char *);
char *readEntirePath(FILE *, size_t *);

void panic(SA::Location, errc_t, const char *);
void warn(SA::Location, warnc_t, const char *);
void syserr(const char *);
void syswarn(const char *);
