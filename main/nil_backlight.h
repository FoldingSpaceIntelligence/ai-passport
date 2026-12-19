// main/nil_backlight.h - screen brightness levels and idle dimming (pure logic,
// host-tested).
//
// Three user levels (high, mid, low) are cycled with long UP on the card page.
// Without a key press for idle_ms the screen drops to the level's idle
// brightness; the next key press restores it.
#pragma once

#include <stdint.h>

typedef enum {
    NIL_BACKLIGHT_HIGH = 0,
    NIL_BACKLIGHT_MID,
    NIL_BACKLIGHT_LOW,
    NIL_BACKLIGHT_LEVELS,
} nil_backlight_level_t;

typedef struct {
    uint8_t level;          // nil_backlight_level_t
    uint32_t idle_ms;
    uint32_t last_key_ms;
} nil_backlight_t;

// Start at `level` (out-of-range values fall back to mid) as if a key was just pressed.
void nil_backlight_init(nil_backlight_t *b, uint8_t level, uint32_t idle_ms, uint32_t now_ms);

// A key was pressed: restart the idle period.
void nil_backlight_key(nil_backlight_t *b, uint32_t now_ms);

// Move to the next level (high -> mid -> low -> high) and return it.
uint8_t nil_backlight_cycle(nil_backlight_t *b);

// Backlight duty in percent at now_ms. Millisecond wrap-around is handled.
uint8_t nil_backlight_percent(const nil_backlight_t *b, uint32_t now_ms);
