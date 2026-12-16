// main/nil_b64.c - see nil_b64.h.
#include "nil_b64.h"

static const char ALPHABET[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void quad(const uint8_t t[3], char *out) {
    out[0] = ALPHABET[t[0] >> 2];
    out[1] = ALPHABET[((t[0] & 0x03) << 4) | (t[1] >> 4)];
    out[2] = ALPHABET[((t[1] & 0x0F) << 2) | (t[2] >> 6)];
    out[3] = ALPHABET[t[2] & 0x3F];
}

void nil_b64_init(nil_b64_t *b) {
    b->n = 0;
}

size_t nil_b64_feed(nil_b64_t *b, const uint8_t *in, size_t len, char *out) {
    size_t w = 0;
    size_t i = 0;
    if (b->n > 0) {
        uint8_t t[3] = { b->carry[0], b->carry[1], 0 };
        while (b->n < 3 && i < len) t[b->n++] = in[i++];
        if (b->n < 3) {
            b->carry[0] = t[0];
            b->carry[1] = t[1];
            return 0;
        }
        quad(t, out);
        w = 4;
        b->n = 0;
    }
    for (; i + 3 <= len; i += 3, w += 4) quad(in + i, out + w);
    while (i < len) b->carry[b->n++] = in[i++];
    return w;
}

size_t nil_b64_finish(nil_b64_t *b, char *out) {
    if (b->n == 0) return 0;
    uint8_t t[3] = { b->carry[0], b->n > 1 ? b->carry[1] : 0, 0 };
    quad(t, out);
    out[3] = '=';
    if (b->n == 1) out[2] = '=';
    b->n = 0;
    return 4;
}
