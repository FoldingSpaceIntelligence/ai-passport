// The card rests on frame 0. A key press plays one clip, rotating through them.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t frame_ms;
    uint16_t frame_count;
    uint16_t clip_count;
    uint16_t clip;          // clip being played, or last played
    uint16_t next_clip;
    bool playing;
    uint32_t play_start_ms;
} nil_avatar_t;

void nil_avatar_init(nil_avatar_t *a, uint16_t clip_count, uint16_t frame_count,
                     uint32_t frame_ms);

// Return to frame 0; the next play continues the rotation.
void nil_avatar_rest(nil_avatar_t *a);
void nil_avatar_trigger(nil_avatar_t *a, uint32_t now_ms);

// Returns to frame 0 at the end of the clip. Handles millisecond wrap-around.
uint16_t nil_avatar_update(nil_avatar_t *a, uint32_t now_ms);
