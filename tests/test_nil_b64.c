// Host test for main/nil_b64.c: streaming Base64 matches one-shot encoding.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_b64.h"

static size_t encode(const uint8_t *in, size_t len, size_t step, char *out) {
    nil_b64_t b;
    nil_b64_init(&b);
    size_t w = 0;
    for (size_t i = 0; i < len; i += step) {
        size_t k = len - i < step ? len - i : step;
        size_t n = nil_b64_feed(&b, in + i, k, out + w);
        assert(n <= nil_b64_len(k));
        w += n;
    }
    w += nil_b64_finish(&b, out + w);
    out[w] = '\0';
    return w;
}

int main(void) {
    char out[128];
    assert(encode((const uint8_t *)"", 0, 1, out) == 0);
    encode((const uint8_t *)"f", 1, 1, out);
    assert(strcmp(out, "Zg==") == 0);
    encode((const uint8_t *)"fo", 2, 1, out);
    assert(strcmp(out, "Zm8=") == 0);
    encode((const uint8_t *)"foo", 3, 1, out);
    assert(strcmp(out, "Zm9v") == 0);

    // Any chunking of binary data gives the same text and the predicted length.
    uint8_t data[50];
    for (size_t i = 0; i < sizeof(data); i++) data[i] = (uint8_t)(i * 37 + 250);
    char ref[128];
    size_t ref_len = encode(data, sizeof(data), sizeof(data), ref);
    assert(ref_len == nil_b64_len(sizeof(data)));
    for (size_t step = 1; step <= 8; step++) {
        assert(encode(data, sizeof(data), step, out) == ref_len);
        assert(strcmp(out, ref) == 0);
    }
    encode((const uint8_t *)"\xFB\xFF", 2, 1, out);
    assert(strcmp(out, "+/8=") == 0);
    puts("test_nil_b64: PASS");
    return 0;
}
