// main/nil_avatar_clip.h - decoder for the tile-delta avatar clips (pure logic,
// host-tested). The file format is documented in tools/nil_make_avatar.py.
//
// All clips share one rest frame (frame 0). Later frames only store the tiles
// that changed since the previous frame, so a player decodes into a single
// RGB565 buffer and walks forward frame by frame. Pixel-art clips store one
// cell per scale x scale block of screen pixels and are expanded on decode.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t width, height;     // screen pixels
    uint16_t tile;              // cells per tile side
    uint16_t clips, frames;
    uint16_t scale;             // screen pixels per cell side
} nil_clips_t;

typedef struct {
    const nil_clips_t *clips;
    uint8_t *buf;           // RGB565 as stored, see the init functions for the size
    uint16_t scale;         // buf pixels per cell side
    uint16_t clip, frame;   // what buf currently holds
} nil_clip_player_t;

// Parse and bounds-check the header; false if the data is not a valid clip file.
bool nil_clips_open(nil_clips_t *c, const uint8_t *data, size_t size);

// Fill buf (width * height * 2 bytes, screen pixels) with the rest frame.
void nil_clip_player_init(nil_clip_player_t *p, const nil_clips_t *clips, uint8_t *buf);
// The same with one buf pixel per cell ((width / scale) * (height / scale) * 2
// bytes), for a display that scales the image up itself.
void nil_clip_player_init_cells(nil_clip_player_t *p, const nil_clips_t *clips, uint8_t *buf);

// Make buf hold the given frame of the given clip. Moving forward within the
// same clip applies only the missing deltas; anything else restarts from the
// rest frame. Returns false (leaving buf on a valid earlier frame) if the
// request is out of range or a record is malformed.
bool nil_clip_player_seek(nil_clip_player_t *p, uint16_t clip, uint16_t frame);
