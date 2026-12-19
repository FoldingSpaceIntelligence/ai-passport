// Host test for main/nil_avatar_clip.c: header checks and tile-delta decoding.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_avatar_clip.h"

// 4x2 pixels in 2x2 tiles (two tiles side by side), 2 clips of 3 frames.
#define W 4
#define H 2
#define TILE 2
#define CLIPS 2
#define FRAMES 3
#define FRAME_BYTES (W * H * 2)
#define OFFSETS_AT (16 + FRAME_BYTES)
#define RECORDS_AT (OFFSETS_AT + CLIPS * FRAMES * 4)

static uint8_t blob[256];
static size_t blob_len;

static void put16(size_t at, uint16_t v) {
    blob[at] = (uint8_t)v;
    blob[at + 1] = (uint8_t)(v >> 8);
}

static void put32(size_t at, uint32_t v) {
    put16(at, (uint16_t)v);
    put16(at + 2, (uint16_t)(v >> 16));
}

// Record with one tile whose four pixels all have the value v.
static void add_record(int clip, int frame, uint16_t tile, uint16_t v) {
    put32(OFFSETS_AT + (size_t)(clip * FRAMES + frame) * 4, (uint32_t)blob_len);
    put16(blob_len, 1);
    put16(blob_len + 2, tile);
    for (int i = 0; i < TILE * TILE; i++) put16(blob_len + 4 + (size_t)i * 2, v);
    blob_len += 4 + TILE * TILE * 2;
}

static void add_empty_record(int clip, int frame) {
    put32(OFFSETS_AT + (size_t)(clip * FRAMES + frame) * 4, (uint32_t)blob_len);
    put16(blob_len, 0);
    blob_len += 2;
}

static void build(void) {
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "NAV1", 4);
    put16(4, W);
    put16(6, H);
    put16(8, TILE);
    put16(10, CLIPS);
    put16(12, FRAMES);
    for (int i = 0; i < W * H; i++) put16(16 + (size_t)i * 2, 0x1111);  // rest
    blob_len = RECORDS_AT;
    add_record(0, 1, 0, 0xAAAA);   // clip 0: left tile changes, then right tile
    add_record(0, 2, 1, 0xBBBB);
    add_empty_record(1, 1);        // clip 1: nothing, then the right tile
    add_record(1, 2, 1, 0xCCCC);
}

static uint16_t px(const uint8_t *buf, int x, int y) {
    const uint8_t *p = buf + (y * W + x) * 2;
    return (uint16_t)(p[0] | p[1] << 8);
}

static void expect(const uint8_t *buf, uint16_t left, uint16_t right) {
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) assert(px(buf, x, y) == (x < TILE ? left : right));
    }
}

// Pixel-art clip: 4x4 screen pixels from 2x2 cells at scale 2, one cell per
// tile, 1 clip of 2 frames. Frame 1 changes cell (1, 1).
static void test_scaled(void) {
    uint8_t s[64] = {0};
    memcpy(s, "NAV1", 4);
    const uint16_t hdr[6] = {4, 4, 1, 1, 2, 2};
    for (int i = 0; i < 6; i++) {
        s[4 + i * 2] = (uint8_t)hdr[i];
        s[5 + i * 2] = (uint8_t)(hdr[i] >> 8);
    }
    const uint16_t rest[4] = {0x0101, 0x0202, 0x0303, 0x0404};
    for (int i = 0; i < 4; i++) {
        s[16 + i * 2] = (uint8_t)rest[i];
        s[17 + i * 2] = (uint8_t)(rest[i] >> 8);
    }
    const size_t offsets = 24, record = offsets + 2 * 4;
    s[offsets + 4] = (uint8_t)record;             // frame 1 record offset
    s[record] = 1;                                // one tile
    s[record + 2] = 3;                            // tile index 3 = cell (1, 1)
    s[record + 4] = 0x99;
    s[record + 5] = 0x09;
    size_t len = record + 6;

    nil_clips_t c;
    nil_clip_player_t p;
    uint8_t buf[4 * 4 * 2];
    assert(nil_clips_open(&c, s, len));
    assert(c.scale == 2 && c.width == 4 && c.height == 4);
    nil_clip_player_init(&p, &c, buf);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            uint16_t v = (uint16_t)(buf[(y * 4 + x) * 2] | buf[(y * 4 + x) * 2 + 1] << 8);
            assert(v == rest[(y / 2) * 2 + x / 2]);
        }
    }
    assert(nil_clip_player_seek(&p, 0, 1));
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            uint16_t v = (uint16_t)(buf[(y * 4 + x) * 2] | buf[(y * 4 + x) * 2 + 1] << 8);
            uint16_t want = (x >= 2 && y >= 2) ? 0x0999 : rest[(y / 2) * 2 + x / 2];
            assert(v == want);
        }
    }

    // Cell resolution: one pixel per cell, the same frames.
    uint8_t cells[2 * 2 * 2];
    nil_clip_player_init_cells(&p, &c, cells);
    for (int i = 0; i < 4; i++) assert((uint16_t)(cells[i * 2] | cells[i * 2 + 1] << 8) == rest[i]);
    assert(nil_clip_player_seek(&p, 0, 1));
    assert((uint16_t)(cells[6] | cells[7] << 8) == 0x0999);
    assert(nil_clip_player_seek(&p, 0, 0));
    assert((uint16_t)(cells[6] | cells[7] << 8) == 0x0404);

    // The screen size must be a whole number of scaled tiles.
    s[4] = 3;
    assert(!nil_clips_open(&c, s, len));
}

int main(void) {
    nil_clips_t c;
    nil_clip_player_t p;
    uint8_t buf[FRAME_BYTES];

    test_scaled();

    build();
    assert(nil_clips_open(&c, blob, blob_len));
    assert(c.width == W && c.height == H && c.clips == CLIPS && c.frames == FRAMES);

    nil_clip_player_init(&p, &c, buf);
    expect(buf, 0x1111, 0x1111);

    // Forward within a clip accumulates deltas, also when frames are skipped.
    assert(nil_clip_player_seek(&p, 0, 1));
    expect(buf, 0xAAAA, 0x1111);
    assert(nil_clip_player_seek(&p, 0, 2));
    expect(buf, 0xAAAA, 0xBBBB);
    assert(nil_clip_player_seek(&p, 0, 0));
    expect(buf, 0x1111, 0x1111);
    assert(nil_clip_player_seek(&p, 0, 2));
    expect(buf, 0xAAAA, 0xBBBB);

    // Switching clips restarts from the rest frame.
    assert(nil_clip_player_seek(&p, 1, 1));
    expect(buf, 0x1111, 0x1111);
    assert(nil_clip_player_seek(&p, 1, 2));
    expect(buf, 0x1111, 0xCCCC);
    assert(p.clip == 1 && p.frame == 2);

    // Out-of-range requests are refused.
    assert(!nil_clip_player_seek(&p, CLIPS, 0));
    assert(!nil_clip_player_seek(&p, 0, FRAMES));

    // A record pointing at a tile outside the image is refused.
    put16(RECORDS_AT + 2, 7);
    assert(nil_clip_player_seek(&p, 0, 0));
    assert(!nil_clip_player_seek(&p, 0, 1));
    expect(buf, 0x1111, 0x1111);
    build();

    // Truncated data and bad headers are rejected.
    assert(!nil_clips_open(&c, blob, RECORDS_AT - 1));
    assert(nil_clips_open(&c, blob, RECORDS_AT + 2));
    nil_clip_player_init(&p, &c, buf);
    assert(!nil_clip_player_seek(&p, 0, 1));
    blob[0] = 'X';
    assert(!nil_clips_open(&c, blob, blob_len));
    build();
    put16(8, 3);  // tile does not divide the width
    assert(!nil_clips_open(&c, blob, blob_len));

    puts("test_nil_avatar_clip: PASS");
    return 0;
}
