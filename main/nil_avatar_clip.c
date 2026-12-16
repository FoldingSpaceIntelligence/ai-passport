// main/nil_avatar_clip.c - see nil_avatar_clip.h.
#include "nil_avatar_clip.h"

#include <string.h>

#define HEADER_BYTES 16

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static size_t cells_x(const nil_clips_t *c) {
    return c->width / c->scale;
}

static size_t cells_y(const nil_clips_t *c) {
    return c->height / c->scale;
}

static size_t offsets_at(const nil_clips_t *c) {
    return HEADER_BYTES + cells_x(c) * cells_y(c) * 2;
}

bool nil_clips_open(nil_clips_t *c, const uint8_t *data, size_t size) {
    if (size < HEADER_BYTES || memcmp(data, "NAV1", 4) != 0) return false;
    c->data = data;
    c->size = size;
    c->width = rd16(data + 4);
    c->height = rd16(data + 6);
    c->tile = rd16(data + 8);
    c->clips = rd16(data + 10);
    c->frames = rd16(data + 12);
    c->scale = rd16(data + 14);
    if (!c->scale) c->scale = 1;
    uint32_t block = (uint32_t)c->tile * c->scale;
    if (!c->width || !c->height || !c->tile || !c->clips || !c->frames ||
        c->width % block || c->height % block) {
        return false;
    }
    return offsets_at(c) + (size_t)c->clips * c->frames * 4 <= size;
}

// Write a run of n cells (RGB565 as stored) starting at cell (cx, cy), each as
// a scale x scale block of buf pixels.
static void put_cells(nil_clip_player_t *p, size_t cx, size_t cy, const uint8_t *src, size_t n) {
    size_t s = p->scale;
    size_t width = cells_x(p->clips) * s;
    uint8_t *row = p->buf + (cy * s * width + cx * s) * 2;
    if (s == 1) {
        memcpy(row, src, n * 2);
        return;
    }
    uint8_t *dst = row;
    for (size_t i = 0; i < n; i++) {
        for (size_t k = 0; k < s; k++, dst += 2) {
            dst[0] = src[i * 2];
            dst[1] = src[i * 2 + 1];
        }
    }
    for (size_t k = 1; k < s; k++) {
        memcpy(row + k * width * 2, row, n * s * 2);
    }
}

static void reset(nil_clip_player_t *p) {
    const nil_clips_t *clips = p->clips;
    p->clip = 0;
    p->frame = 0;
    const uint8_t *rest = clips->data + HEADER_BYTES;
    for (size_t y = 0; y < cells_y(clips); y++) {
        put_cells(p, 0, y, rest + y * cells_x(clips) * 2, cells_x(clips));
    }
}

void nil_clip_player_init(nil_clip_player_t *p, const nil_clips_t *clips, uint8_t *buf) {
    p->clips = clips;
    p->buf = buf;
    p->scale = clips->scale;
    reset(p);
}

void nil_clip_player_init_cells(nil_clip_player_t *p, const nil_clips_t *clips, uint8_t *buf) {
    p->clips = clips;
    p->buf = buf;
    p->scale = 1;
    reset(p);
}

static bool apply(nil_clip_player_t *p, uint16_t clip, uint16_t frame) {
    const nil_clips_t *c = p->clips;
    size_t off = rd32(c->data + offsets_at(c) + ((size_t)clip * c->frames + frame) * 4);
    if (off < offsets_at(c) || off + 2 > c->size) return false;
    uint16_t count = rd16(c->data + off);
    size_t row_bytes = (size_t)c->tile * 2;
    size_t tile_bytes = row_bytes * c->tile;
    size_t tiles_x = cells_x(c) / c->tile;
    size_t tile_total = tiles_x * (cells_y(c) / c->tile);
    off += 2;
    if (off + count * (2 + tile_bytes) > c->size) return false;
    for (uint16_t i = 0; i < count; i++, off += 2 + tile_bytes) {
        size_t t = rd16(c->data + off);
        if (t >= tile_total) return false;
        size_t x0 = (t % tiles_x) * c->tile, y0 = (t / tiles_x) * c->tile;
        const uint8_t *src = c->data + off + 2;
        for (uint16_t y = 0; y < c->tile; y++) {
            put_cells(p, x0, y0 + y, src + y * row_bytes, c->tile);
        }
    }
    return true;
}

bool nil_clip_player_seek(nil_clip_player_t *p, uint16_t clip, uint16_t frame) {
    const nil_clips_t *c = p->clips;
    if (clip >= c->clips || frame >= c->frames) return false;
    if (frame == 0 || clip != p->clip || frame < p->frame) {
        reset(p);
        p->clip = clip;
    }
    while (p->frame < frame) {
        if (!apply(p, clip, (uint16_t)(p->frame + 1))) return false;
        p->frame++;
    }
    return true;
}
