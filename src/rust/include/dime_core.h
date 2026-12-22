#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    DIME_OK = 0,
    DIME_INVALID_ARGUMENT = 1,
    DIME_INVALID_HANDLE = 2,
    DIME_INVALID_UTF16 = 3,
    DIME_BUFFER_TOO_SMALL = 4,
    DIME_INTERNAL_ERROR = 5
};

// Test interface. Handles expire on release or library unload.
// Callers own all input and output buffers. Lengths count UTF-16 code units.
typedef uint64_t DimeHandle;
int32_t dime_text_create(DimeHandle* handle);
int32_t dime_text_release(DimeHandle handle);
int32_t dime_text_append(DimeHandle handle, const uint16_t* text, size_t length, size_t* end_offset);
// The output contains no terminator. Pass NULL and zero to query the required length.
int32_t dime_text_copy(DimeHandle handle, uint16_t* output, size_t capacity, size_t* required);

#ifdef __cplusplus
}
#endif
