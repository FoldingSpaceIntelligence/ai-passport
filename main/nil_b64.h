// main/nil_b64.h - streaming Base64 encoder (pure logic, host-tested).
//
// The speech service takes the WAV file Base64-encoded inside a JSON body, so a
// 30-minute recording (29 MB) is encoded chunk by chunk while it is uploaded.
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t carry[2];
    uint8_t n;
} nil_b64_t;

// Encoded length of `n` input bytes, padding included.
static inline size_t nil_b64_len(size_t n) {
    return (n + 2) / 3 * 4;
}

void nil_b64_init(nil_b64_t *b);
// Encode `len` more bytes into `out` (room for nil_b64_len(len) chars) and
// return the number of chars written. Up to two bytes wait for the next call.
size_t nil_b64_feed(nil_b64_t *b, const uint8_t *in, size_t len, char *out);
// Flush the remaining bytes with padding (at most 4 chars).
size_t nil_b64_finish(nil_b64_t *b, char *out);
