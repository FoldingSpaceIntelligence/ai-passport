// main/nil_avatar.c - see nil_avatar.h.
#include "nil_avatar.h"

void nil_avatar_init(nil_avatar_t *a, uint16_t clip_count, uint16_t frame_count,
                     uint32_t frame_ms) {
    a->frame_count = frame_count;
    a->clip_count = clip_count ? clip_count : 1;
    a->clip = 0;
    a->next_clip = 0;
    a->frame_ms = frame_ms ? frame_ms : 1;
    a->play_start_ms = 0;
    nil_avatar_rest(a);
}

void nil_avatar_rest(nil_avatar_t *a) {
    a->playing = false;
}

void nil_avatar_trigger(nil_avatar_t *a, uint32_t now_ms) {
    a->playing = a->frame_count > 1;
    if (a->playing) {
        a->clip = a->next_clip;
        a->next_clip = (uint16_t)((a->clip + 1) % a->clip_count);
    }
    a->play_start_ms = now_ms;
}

uint16_t nil_avatar_update(nil_avatar_t *a, uint32_t now_ms) {
    if (!a->playing) return 0;
    uint32_t frame = (now_ms - a->play_start_ms) / a->frame_ms;
    if (frame >= a->frame_count) {
        a->playing = false;
        return 0;
    }
    return (uint16_t)frame;
}
