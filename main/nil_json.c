// main/nil_json.c - see nil_json.h.
#include "nil_json.h"

#include <string.h>

enum {
    S_VALUE = 0,      // a value must follow
    S_VALUE_OR_END,   // after '[': a value or ']'
    S_KEY_OR_END,     // after '{': a key or '}'
    S_KEY,            // after ',' in an object
    S_COLON,
    S_AFTER_VALUE,    // ',' or the end of the container
    S_STRING,
    S_ESCAPE,
    S_UNICODE,
    S_LITERAL,        // number, true, false, null
    S_DONE,
};

void nil_json_pick_init(nil_json_pick_t *p, const char *const *path, int path_len,
                        nil_json_sink_t sink, void *ctx) {
    memset(p, 0, sizeof(*p));
    if (path_len > NIL_JSON_MAX_PATH) path_len = NIL_JSON_MAX_PATH;
    for (int i = 0; i < path_len; i++) p->path[i] = path[i];
    p->path_len = (uint8_t)path_len;
    p->sink = sink;
    p->ctx = ctx;
    p->state = S_VALUE;
    p->value_match = 0;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void emit(nil_json_pick_t *p, const char *data, size_t len) {
    if (len == 0) return;
    if (p->in_key) {
        for (size_t i = 0; i < len; i++) {
            if (p->key_len < NIL_JSON_KEY_MAX) p->key[p->key_len++] = data[i];
            else p->key_overflow = true;
        }
    } else if (p->capture && p->sink) {
        p->sink(p->ctx, data, len);
    }
}

static void emit_codepoint(nil_json_pick_t *p, uint32_t cp) {
    char b[4];
    size_t n;
    if (cp < 0x80) {
        b[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        b[0] = (char)(0xF0 | (cp >> 18));
        b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    emit(p, b, n);
}

// A high surrogate not followed by a low one becomes U+FFFD.
static void flush_surrogate(nil_json_pick_t *p) {
    if (p->high_surrogate) {
        p->high_surrogate = 0;
        emit_codepoint(p, 0xFFFD);
    }
}

static void unicode_escape(nil_json_pick_t *p, uint32_t cp) {
    if (cp >= 0xD800 && cp <= 0xDBFF) {
        flush_surrogate(p);
        p->high_surrogate = cp;
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
        if (p->high_surrogate) {
            uint32_t full = 0x10000 + ((p->high_surrogate - 0xD800) << 10) + (cp - 0xDC00);
            p->high_surrogate = 0;
            emit_codepoint(p, full);
        } else {
            emit_codepoint(p, 0xFFFD);
        }
    } else {
        flush_surrogate(p);
        emit_codepoint(p, cp);
    }
}

static nil_json_result_t fail(nil_json_pick_t *p) {
    p->result = NIL_JSON_ERROR;
    return p->result;
}

static bool push(nil_json_pick_t *p, char kind) {
    if (p->depth >= NIL_JSON_MAX_DEPTH) return false;
    p->kind[p->depth] = kind;
    p->match[p->depth] = p->value_match;
    p->depth++;
    return true;
}

// The value just read is complete.
static void value_done(nil_json_pick_t *p) {
    p->state = p->depth == 0 ? S_DONE : S_AFTER_VALUE;
    if (p->state == S_DONE) p->result = NIL_JSON_END;
}

static bool pop(nil_json_pick_t *p, char close) {
    if (p->depth == 0) return false;
    char open = p->kind[p->depth - 1];
    if ((close == '}' && open != '{') || (close == ']' && open != '[')) return false;
    p->depth--;
    value_done(p);
    return true;
}

static void begin_string(nil_json_pick_t *p, bool key) {
    p->in_key = key;
    p->capture = !key && p->value_match >= 0 && p->value_match == p->path_len;
    p->key_len = 0;
    p->key_overflow = false;
    p->high_surrogate = 0;
    p->state = S_STRING;
}

// Start a value at character c. Returns false on a syntax error.
static bool begin_value(nil_json_pick_t *p, char c) {
    if (c == '{') {
        if (!push(p, '{')) return false;
        p->state = S_KEY_OR_END;
    } else if (c == '[') {
        if (!push(p, '[')) return false;
        p->state = S_VALUE_OR_END;
    } else if (c == '"') {
        begin_string(p, false);
    } else if (c == '-' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) {
        p->state = S_LITERAL;
    } else {
        return false;
    }
    return true;
}

static void key_done(nil_json_pick_t *p) {
    p->in_key = false;
    p->key[p->key_len] = '\0';
    int8_t m = p->match[p->depth - 1];
    p->value_match = -1;
    if (m >= 0 && m < p->path_len && !p->key_overflow && strcmp(p->key, p->path[m]) == 0) {
        p->value_match = (int8_t)(m + 1);
    }
    p->state = S_COLON;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

nil_json_result_t nil_json_pick_feed(nil_json_pick_t *p, const char *data, size_t len) {
    size_t i = 0;
    while (i < len && p->result == NIL_JSON_RUNNING) {
        char c = data[i];
        switch (p->state) {
        case S_STRING: {
            size_t j = i;
            while (j < len && data[j] != '"' && data[j] != '\\') j++;
            if (j > i) {
                flush_surrogate(p);
                emit(p, data + i, j - i);
                i = j;
                continue;
            }
            if (c == '\\') {
                p->state = S_ESCAPE;
            } else {
                flush_surrogate(p);
                if (p->in_key) {
                    key_done(p);
                } else if (p->capture) {
                    p->capture = false;
                    p->result = NIL_JSON_FOUND;
                } else {
                    value_done(p);
                }
            }
            break;
        }
        case S_ESCAPE: {
            const char *from = "\"\\/bfnrt";
            const char *to = "\"\\/\b\f\n\r\t";
            const char *hit = c ? strchr(from, c) : NULL;
            if (c == 'u') {
                p->hex = 0;
                p->hex_n = 0;
                p->state = S_UNICODE;
                break;
            }
            if (!hit) return fail(p);
            flush_surrogate(p);
            emit(p, &to[hit - from], 1);
            p->state = S_STRING;
            break;
        }
        case S_UNICODE: {
            int v = hex_value(c);
            if (v < 0) return fail(p);
            p->hex = (p->hex << 4) | (uint32_t)v;
            if (++p->hex_n == 4) {
                unicode_escape(p, p->hex);
                p->state = S_STRING;
            }
            break;
        }
        case S_LITERAL:
            if (c == ',' || c == '}' || c == ']' || is_space(c)) {
                value_done(p);
                continue;   // the delimiter belongs to the next state
            }
            break;
        default:
            if (is_space(c)) break;
            switch (p->state) {
            case S_VALUE:
                if (!begin_value(p, c)) return fail(p);
                break;
            case S_VALUE_OR_END:
                if (c == ']') {
                    if (!pop(p, c)) return fail(p);
                } else {
                    p->value_match = p->match[p->depth - 1];
                    if (!begin_value(p, c)) return fail(p);
                }
                break;
            case S_KEY_OR_END:
                if (c == '}') {
                    if (!pop(p, c)) return fail(p);
                } else if (c == '"') {
                    begin_string(p, true);
                } else {
                    return fail(p);
                }
                break;
            case S_KEY:
                if (c != '"') return fail(p);
                begin_string(p, true);
                break;
            case S_COLON:
                if (c != ':') return fail(p);
                p->state = S_VALUE;
                break;
            case S_AFTER_VALUE:
                if (c == ',') {
                    if (p->kind[p->depth - 1] == '{') {
                        p->state = S_KEY;
                    } else {
                        p->value_match = p->match[p->depth - 1];
                        p->state = S_VALUE;
                    }
                } else if (c == '}' || c == ']') {
                    if (!pop(p, c)) return fail(p);
                } else {
                    return fail(p);
                }
                break;
            case S_DONE:
                break;
            }
            break;
        }
        i++;
    }
    return p->result;
}

static size_t escape_one(unsigned char c, char *out) {
    static const char hex[] = "0123456789abcdef";
    char e = 0;
    switch (c) {
    case '"':  e = '"'; break;
    case '\\': e = '\\'; break;
    case '\n': e = 'n'; break;
    case '\r': e = 'r'; break;
    case '\t': e = 't'; break;
    case '\b': e = 'b'; break;
    case '\f': e = 'f'; break;
    default:
        if (c >= 0x20) {
            if (out) out[0] = (char)c;
            return 1;
        }
        if (out) {
            memcpy(out, "\\u00", 4);
            out[4] = hex[c >> 4];
            out[5] = hex[c & 0xF];
        }
        return 6;
    }
    if (out) {
        out[0] = '\\';
        out[1] = e;
    }
    return 2;
}

size_t nil_json_escaped_len(const char *s, size_t len) {
    size_t n = 0;
    for (size_t i = 0; i < len; i++) n += escape_one((unsigned char)s[i], NULL);
    return n;
}

size_t nil_json_escape(const char *s, size_t len, char *out) {
    size_t n = 0;
    for (size_t i = 0; i < len; i++) n += escape_one((unsigned char)s[i], out + n);
    return n;
}
