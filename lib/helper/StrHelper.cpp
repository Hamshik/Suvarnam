// runtime.c
#include "../../include/utils/utf-8_lib/utf8/unchecked.hpp"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

extern "C" void *_SA_malloc(size_t size) {
    return malloc(size);
}

struct SAArrayHeader {
    size_t count;
    size_t elementSize;
};

static SAArrayHeader *arrayHeader(void *data) {
    return data ? static_cast<SAArrayHeader *>(data) - 1 : nullptr;
}

extern "C" void *_SA_array_malloc(size_t elementSize, size_t count) {
    if (elementSize && count > (SIZE_MAX - sizeof(SAArrayHeader)) / elementSize)
        return nullptr;
    auto *header = static_cast<SAArrayHeader *>(
        calloc(1, sizeof(SAArrayHeader) + elementSize * count));
    if (!header)
        return nullptr;
    header->count = count;
    header->elementSize = elementSize;
    return header + 1;
}

extern "C" size_t _SA_array_length(void *data) {
    SAArrayHeader *header = arrayHeader(data);
    return header ? header->count : 0;
}

extern "C" void _SA_array_free(void *data) {
    free(arrayHeader(data));
}

using SAElementInitializer = void (*)(void *, void *);
using SAClassDestructor = void (*)(void *);

extern "C" void init_all_elems(void *data, size_t count, size_t elementSize,
                                SAElementInitializer initialize,
                                void *context) {
    if (!data || !initialize || elementSize == 0)
        return;
    auto *element = static_cast<unsigned char *>(data);
    for (size_t i = 0; i < count; ++i)
        initialize(element + i * elementSize, context);
}

extern "C" void _SA_free_obj_array(void *data, size_t count,
                                    size_t elementSize,
                                    SAClassDestructor destroy) {
    if (!data)
        return;
    if (destroy && elementSize) {
        auto *element = static_cast<unsigned char *>(data);
        for (size_t i = count; i > 0; --i)
            destroy(element + (i - 1) * elementSize);
    }
    _SA_array_free(data);
}

extern "C" void _SA_free_ptr_array(void *data, size_t count,
                                    SAClassDestructor destroy) {
    if (!data)
        return;
    auto **items = static_cast<void **>(data);
    for (size_t i = count; i > 0; --i) {
        void *item = items[i - 1];
        if (item) {
            if (destroy)
                destroy(item);
            free(item);
        }
    }
    _SA_array_free(data);
}

extern "C" void _SA_free_ptr_list(void *data, size_t count,
                                    SAClassDestructor destroy) {
    if (!data)
        return;
    auto **items = static_cast<void **>(data);
    for (size_t i = count; i > 0; --i) {
        void *item = items[i - 1];
        if (item) {
            if (destroy)
                destroy(item);
            free(item);
            items[i - 1] = nullptr;
        }
    }
}

extern "C" void _SA_free(void *ptr) {
    free(ptr);
}

void _SA_free_ls(void *data, size_t len) {
    void **items = static_cast<void **>(data);
    for (size_t i = 0; i < len; ++i)
        free(items[i]);
    free(data);
}

extern "C" char* _SA_concat(char* a, char* b) {
    size_t lenA = strlen(a);
    size_t lenB = strlen(b);

    char* res = new char[lenA + lenB + 1];

    memcpy(res, a, lenA);
    memcpy(res + lenA, b, lenB);

    res[lenA + lenB] = '\0';
    return res;
}

extern "C" char* _SA_mulstr(char* str, int n) {
    if (!str) return NULL;
    if (n <= 0) return strdup(""); // Return empty string for 0 or negative reps

    size_t len = strlen(str);
    // Allocate enough memory for all copies plus the null terminator
    char* res = (char*)malloc(len * n + 1);
    if (!res) return NULL;

    for (int i = 0; i < n; i++) {
        memcpy(res + (i * len), str, len);
    }

    // FIX: Terminate at the end of the total length, not the original length
    res[len * n] = '\0'; 
    return res;
}


// Returns the Unicode Code Point at the specified character index (O(N) time,
// O(1) memory)
extern "C" uint32_t _SA_getCharAt(const char *str, size_t target_index) {
  if (!str)
    return 0;

  const char *it = str;
  const char *end = str + strlen(str);
  if (utf8::find_invalid(it, end) != end)
    return 0xFFFD;

  size_t current_char_idx = 0;
  while (it < end) {
    uint32_t code_point = utf8::unchecked::next(it);
    if (current_char_idx == target_index)
      return code_point;
    ++current_char_idx;
  }

  return 0;
}

// Encode a Unicode code point (uint32_t) as a null-terminated UTF-8
// sequence. Returns a malloc'd buffer (caller must free).
extern "C" char* SA_encode_cp(uint32_t cp) {
  if (cp > 0x10FFFF ||
      (cp >= 0xD800 && cp <= 0xDFFF))
    cp = 0xFFFD;

  char buf[5] = {0, 0, 0, 0, 0};
  char *end = utf8::unchecked::append(cp, buf);
  size_t len = static_cast<size_t>(end - buf);

  char *out = (char *)malloc(len + 1);
  if (!out)
    return NULL;
  memcpy(out, buf, len);
  out[len] = '\0';
  return out;
}
