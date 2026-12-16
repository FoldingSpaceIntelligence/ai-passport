// main/nil_json.h - streaming JSON helpers for the cloud worker (pure logic, host-tested).
//
// nil_json_pick_t reads a JSON document in chunks of any size and passes the
// decoded value of one string field to a sink without holding the document in
// memory: the speech service answers 30 minutes of audio with about 1 MB of
// word timings after the text we need. The field is named by a key path from
// the root. Arrays are transparent, so {"choices", "message", "content"} matches
// choices[0].message.content. Only the first match is reported.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_JSON_MAX_DEPTH 12
#define NIL_JSON_MAX_PATH  4
#define NIL_JSON_KEY_MAX   24

typedef enum {
    NIL_JSON_RUNNING = 0,   // keep feeding
    NIL_JSON_FOUND,         // the whole value went to the sink; stop feeding
    NIL_JSON_END,           // the document ended without the field
    NIL_JSON_ERROR,         // malformed or nested deeper than NIL_JSON_MAX_DEPTH
} nil_json_result_t;

typedef void (*nil_json_sink_t)(void *ctx, const char *data, size_t len);

typedef struct {
    const char *path[NIL_JSON_MAX_PATH];
    uint8_t path_len;
    nil_json_sink_t sink;
    void *ctx;
    uint8_t state;
    uint8_t depth;
    char kind[NIL_JSON_MAX_DEPTH];      // '{' or '['
    int8_t match[NIL_JSON_MAX_DEPTH];   // path entries matched by the container, -1 off the path
    int8_t value_match;                 // the same for the value being read
    bool in_key;
    bool capture;
    char key[NIL_JSON_KEY_MAX + 1];
    uint8_t key_len;
    bool key_overflow;
    uint32_t hex;
    uint8_t hex_n;
    uint32_t high_surrogate;
    nil_json_result_t result;
} nil_json_pick_t;

void nil_json_pick_init(nil_json_pick_t *p, const char *const *path, int path_len,
                        nil_json_sink_t sink, void *ctx);
nil_json_result_t nil_json_pick_feed(nil_json_pick_t *p, const char *data, size_t len);

// Bytes needed to write `len` bytes as the inside of a JSON string. Works byte
// by byte, so a text can be measured and escaped in chunks split anywhere.
size_t nil_json_escaped_len(const char *s, size_t len);
// Escape into `out`, which must hold nil_json_escaped_len(s, len) bytes; returns bytes written.
size_t nil_json_escape(const char *s, size_t len, char *out);
