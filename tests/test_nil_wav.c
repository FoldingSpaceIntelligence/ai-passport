// Host test for main/nil_wav.h.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_wav.h"

static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t u16(const uint8_t *p) {
    return (uint16_t)(p[0] | p[1] << 8);
}

int main(void) {
    uint8_t h[NIL_WAV_HEADER_BYTES];
    nil_wav_header(h, 16000, 8000, 16, 1);
    assert(memcmp(h, "RIFF", 4) == 0);
    assert(u32(h + 4) == 36 + 16000);
    assert(memcmp(h + 8, "WAVEfmt ", 8) == 0);
    assert(u32(h + 16) == 16);
    assert(u16(h + 20) == 1);
    assert(u16(h + 22) == 1);
    assert(u32(h + 24) == 8000);
    assert(u32(h + 28) == 16000);
    assert(u16(h + 32) == 2);
    assert(u16(h + 34) == 16);
    assert(memcmp(h + 36, "data", 4) == 0);
    assert(u32(h + 40) == 16000);

    nil_wav_header(h, 0, 16000, 16, 2);
    assert(u32(h + 4) == 36 && u32(h + 28) == 64000 && u16(h + 32) == 4 && u32(h + 40) == 0);
    puts("test_nil_wav: PASS");
    return 0;
}
