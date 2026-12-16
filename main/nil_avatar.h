// main/nil_avatar.h - avatar idle timing for the card page (pure logic, host-tested).
//
// The avatar rests on frame 0. It plays one clip through when the idle period
// elapses or when trigger() is called (UP/DOWN on the card page); either start
// restarts the idle period, so the avatar stays still for a full period after
// every play. Successive plays rotate through the clips in order.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t frame_ms;
    uint32_t idle_ms;
    uint16_t frame_count;
    uint16_t clip_count;
    uint16_t clip;          // clip being played, or last played
    uint16_t next_clip;
    bool playing;
    uint32_t play_start_ms;
    uint32_t next_auto_ms;
} nil_avatar_t;

// Rest on frame 0; the first automatic play (clip 0) happens idle_ms after now_ms.
void nil_avatar_init(nil_avatar_t *a, uint16_t clip_count, uint16_t frame_count,
                     uint32_t frame_ms, uint32_t idle_ms, uint32_t now_ms);

// Rest on frame 0 and restart the idle period, e.g. when the card page is shown
// again. The rotation continues where it left off.
void nil_avatar_rest(nil_avatar_t *a, uint32_t now_ms);

// Play the next clip from frame 0 now and restart the idle period.
void nil_avatar_trigger(nil_avatar_t *a, uint32_t now_ms);

// Frame of a->clip to show at now_ms. Starts the automatic play when it is due
// and returns to frame 0 once the clip has finished. Millisecond wrap-around is
// handled.
uint16_t nil_avatar_update(nil_avatar_t *a, uint32_t now_ms);
