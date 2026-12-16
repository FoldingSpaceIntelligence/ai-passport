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

static size_t frame_bytes(const nil_clips_t *c) {
    return (size_t)c->width * c->height * 2;
}

static size_t offsets_at(const nil_clips_t *c) {
    return HEADER_BYTES + frame_bytes(c);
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
    if (!c->width || !c->height || !c->tile || !c->clips || !c->frames ||
        c->width % c->tile || c->height % c->tile) {
        return false;
    }
    return offsets_at(c) + (size_t)c->clips * c->frames * 4 <= size;
}

void nil_clip_player_init(nil_clip_player_t *p, const nil_clips_t *clips, uint8_t *buf) {
    p->clips = clips;
    p->buf = buf;
    p->clip = 0;
    p->frame = 0;
    memcpy(buf, clips->data + HEADER_BYTES, frame_bytes(clips));
}

static bool apply(nil_clip_player_t *p, uint16_t clip, uint16_t frame) {
    const nil_clips_t *c = p->clips;
    size_t off = rd32(c->data + offsets_at(c) + ((size_t)clip * c->frames + frame) * 4);
    if (off < offsets_at(c) || off + 2 > c->size) return false;
    uint16_t count = rd16(c->data + off);
    size_t row_bytes = (size_t)c->tile * 2;
    size_t tile_bytes = row_bytes * c->tile;
    size_t tiles_x = c->width / c->tile;
    size_t tile_total = tiles_x * (c->height / c->tile);
    off += 2;
    if (off + count * (2 + tile_bytes) > c->size) return false;
    for (uint16_t i = 0; i < count; i++, off += 2 + tile_bytes) {
        size_t t = rd16(c->data + off);
        if (t >= tile_total) return false;
        size_t x0 = (t % tiles_x) * c->tile, y0 = (t / tiles_x) * c->tile;
        const uint8_t *src = c->data + off + 2;
        for (uint16_t y = 0; y < c->tile; y++) {
            memcpy(p->buf + ((y0 + y) * c->width + x0) * 2, src + y * row_bytes, row_bytes);
        }
    }
    return true;
}

bool nil_clip_player_seek(nil_clip_player_t *p, uint16_t clip, uint16_t frame) {
    const nil_clips_t *c = p->clips;
    if (clip >= c->clips || frame >= c->frames) return false;
    if (frame == 0 || clip != p->clip || frame < p->frame) {
        nil_clip_player_init(p, c, p->buf);
        p->clip = clip;
    }
    while (p->frame < frame) {
        if (!apply(p, clip, (uint16_t)(p->frame + 1))) return false;
        p->frame++;
    }
    return true;
}
