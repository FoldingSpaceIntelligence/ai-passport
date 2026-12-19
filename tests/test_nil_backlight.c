// Host test for main/nil_backlight.c: levels, cycling and idle dimming.
#include <assert.h>
#include <stdio.h>

#include "nil_backlight.h"

#define IDLE_MS 30000

int main(void) {
    nil_backlight_t b;

    // Unknown stored levels fall back to mid.
    nil_backlight_init(&b, 7, IDLE_MS, 0);
    assert(b.level == NIL_BACKLIGHT_MID);
    assert(nil_backlight_percent(&b, 0) == 50);

    // Dims after 30 s without a key, restores on the next key.
    assert(nil_backlight_percent(&b, IDLE_MS - 1) == 50);
    assert(nil_backlight_percent(&b, IDLE_MS) == 15);
    nil_backlight_key(&b, 40000);
    assert(nil_backlight_percent(&b, 40000) == 50);
    assert(nil_backlight_percent(&b, 40000 + IDLE_MS) == 15);

    // high -> mid -> low -> high, each with its own idle level.
    nil_backlight_init(&b, NIL_BACKLIGHT_HIGH, IDLE_MS, 0);
    assert(nil_backlight_percent(&b, 0) == 100 && nil_backlight_percent(&b, IDLE_MS) == 30);
    assert(nil_backlight_cycle(&b) == NIL_BACKLIGHT_MID);
    assert(nil_backlight_cycle(&b) == NIL_BACKLIGHT_LOW);
    assert(nil_backlight_percent(&b, 0) == 20 && nil_backlight_percent(&b, IDLE_MS) == 6);
    assert(nil_backlight_cycle(&b) == NIL_BACKLIGHT_HIGH);

    // Millisecond counter wrap-around.
    nil_backlight_init(&b, NIL_BACKLIGHT_MID, IDLE_MS, 0xFFFFFF00u);
    assert(nil_backlight_percent(&b, 0x00000100u) == 50);
    assert(nil_backlight_percent(&b, 0xFFFFFF00u + IDLE_MS) == 15);

    puts("test_nil_backlight: PASS");
    return 0;
}
