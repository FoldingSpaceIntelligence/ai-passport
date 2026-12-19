// main/nil_wav.h - 44-byte PCM WAV header (pure logic, host-tested).
#pragma once

#include <stdint.h>

#define NIL_WAV_HEADER_BYTES 44

static inline void nil_wav_put_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static inline void nil_wav_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// Fill a canonical little-endian PCM header for data_bytes of sample data.
static inline void nil_wav_header(uint8_t out[NIL_WAV_HEADER_BYTES], uint32_t data_bytes,
                                  uint32_t sample_rate, uint16_t bits, uint16_t channels) {
    const uint16_t block = (uint16_t)(channels * (bits / 8));
    const uint8_t riff[4] = { 'R', 'I', 'F', 'F' };
    const uint8_t wave[8] = { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
    const uint8_t data[4] = { 'd', 'a', 't', 'a' };
    for (int i = 0; i < 4; i++) out[i] = riff[i];
    nil_wav_put_u32(out + 4, 36u + data_bytes);
    for (int i = 0; i < 8; i++) out[8 + i] = wave[i];
    nil_wav_put_u32(out + 16, 16);              // fmt chunk size
    nil_wav_put_u16(out + 20, 1);               // PCM
    nil_wav_put_u16(out + 22, channels);
    nil_wav_put_u32(out + 24, sample_rate);
    nil_wav_put_u32(out + 28, sample_rate * block);
    nil_wav_put_u16(out + 32, block);
    nil_wav_put_u16(out + 34, bits);
    for (int i = 0; i < 4; i++) out[36 + i] = data[i];
    nil_wav_put_u32(out + 40, data_bytes);
}
