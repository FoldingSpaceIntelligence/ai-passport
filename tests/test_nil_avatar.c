// Host test for triggered playback, clip rotation and the static resting frame.
#include <assert.h>
#include <stdio.h>

#include "nil_avatar.h"

#define FRAMES 32
#define FRAME_MS 125

int main(void) {
    nil_avatar_t a;
    nil_avatar_init(&a, 3, FRAMES, FRAME_MS);
    assert(nil_avatar_update(&a, 60000) == 0 && !a.playing);

    nil_avatar_trigger(&a, 61000);
    assert(a.clip == 0 && a.playing);
    assert(nil_avatar_update(&a, 61000 + FRAME_MS) == 1);
    assert(nil_avatar_update(&a, 61000 + 31 * FRAME_MS) == 31);
    assert(nil_avatar_update(&a, 61000 + 32 * FRAME_MS) == 0 && !a.playing);
    assert(nil_avatar_update(&a, 121000) == 0 && !a.playing);

    nil_avatar_trigger(&a, 122000);
    assert(a.clip == 1 && a.playing);
    nil_avatar_trigger(&a, 122500);
    assert(a.clip == 2 && nil_avatar_update(&a, 122500) == 0);
    nil_avatar_rest(&a);
    assert(nil_avatar_update(&a, 180000) == 0 && !a.playing);

    nil_avatar_trigger(&a, 0xFFFFFFA0u);
    assert(a.clip == 0 && a.playing);
    assert(nil_avatar_update(&a, 0xFFFFFFA0u + 2 * FRAME_MS) == 2);

    nil_avatar_init(&a, 1, 1, FRAME_MS);
    nil_avatar_trigger(&a, 5);
    assert(!a.playing && nil_avatar_update(&a, 10) == 0);
    puts("test_nil_avatar: PASS");
    return 0;
}
