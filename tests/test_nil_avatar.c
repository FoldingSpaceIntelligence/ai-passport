// Host test for main/nil_avatar.c: idle timing, UP/DOWN triggering and clip rotation.
#include <assert.h>
#include <stdio.h>

#include "nil_avatar.h"

#define CLIPS 1
#define FRAMES 32
#define FRAME_MS 125
#define IDLE_MS 60000

static void test_rotation(void) {
    nil_avatar_t a;
    nil_avatar_init(&a, 4, FRAMES, FRAME_MS, 30000, 0);

    // Automatic plays every 30 s walk through the clips in order and wrap.
    assert(nil_avatar_update(&a, 29999) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 30000) == 0 && a.playing && a.clip == 0);
    assert(nil_avatar_update(&a, 35000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 60000) == 0 && a.playing && a.clip == 1);
    assert(nil_avatar_update(&a, 65000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 90000) == 0 && a.playing && a.clip == 2);

    // UP/DOWN takes the next clip too and restarts the 30 s period.
    nil_avatar_trigger(&a, 100000);
    assert(a.playing && a.clip == 3);
    assert(nil_avatar_update(&a, 120000) == 0 && !a.playing);   // old deadline ignored
    assert(nil_avatar_update(&a, 129999) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 130000) == 0 && a.playing && a.clip == 0);

    // Resting (back to the card page) keeps the rotation position.
    nil_avatar_rest(&a, 140000);
    assert(!a.playing && a.clip == 0);
    nil_avatar_trigger(&a, 141000);
    assert(a.clip == 1);
}

int main(void) {
    nil_avatar_t a;

    test_rotation();

    // Still on frame 0 until the minute has passed.
    nil_avatar_init(&a, CLIPS, FRAMES, FRAME_MS, IDLE_MS, 1000);
    assert(nil_avatar_update(&a, 1000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 30000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 60999) == 0 && !a.playing);

    // Automatic play once per minute, then back to frame 0.
    assert(nil_avatar_update(&a, 61000) == 0 && a.playing);
    assert(nil_avatar_update(&a, 61000 + FRAME_MS) == 1);
    assert(nil_avatar_update(&a, 61000 + 31 * FRAME_MS) == 31);
    assert(nil_avatar_update(&a, 61000 + 32 * FRAME_MS) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 100000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 121000) == 0 && a.playing);   // next minute
    assert(nil_avatar_update(&a, 126000) == 0 && !a.playing);

    // UP/DOWN plays immediately and restarts the idle minute.
    nil_avatar_init(&a, CLIPS, FRAMES, FRAME_MS, IDLE_MS, 0);
    nil_avatar_trigger(&a, 10000);
    assert(nil_avatar_update(&a, 10000 + 5 * FRAME_MS) == 5);
    assert(nil_avatar_update(&a, 20000) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 60000) == 0 && !a.playing);   // old deadline ignored
    assert(nil_avatar_update(&a, 69999) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 70000) == 0 && a.playing);

    // A press during a play restarts from frame 0.
    nil_avatar_trigger(&a, 80000);
    assert(nil_avatar_update(&a, 80000 + 10 * FRAME_MS) == 10);
    nil_avatar_trigger(&a, 81500);
    assert(nil_avatar_update(&a, 81500) == 0 && a.playing);
    assert(nil_avatar_update(&a, 81500 + 2 * FRAME_MS) == 2);

    // Returning to the card rests and waits a full minute again.
    nil_avatar_rest(&a, 90000);
    assert(nil_avatar_update(&a, 90001) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 149999) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 150000) == 0 && a.playing);

    // Millisecond counter wrap-around.
    nil_avatar_init(&a, CLIPS, FRAMES, FRAME_MS, IDLE_MS, 0xFFFFFF00u);
    assert(nil_avatar_update(&a, 0x00000010u) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 0xFFFFFF00u + IDLE_MS) == 0 && a.playing);
    assert(nil_avatar_update(&a, 0xFFFFFF00u + IDLE_MS + 3 * FRAME_MS) == 3);

    // A single-frame clip never "plays".
    nil_avatar_init(&a, CLIPS, 1, FRAME_MS, IDLE_MS, 0);
    nil_avatar_trigger(&a, 5);
    assert(!a.playing && nil_avatar_update(&a, 10) == 0);

    puts("test_nil_avatar: PASS");
    return 0;
}
