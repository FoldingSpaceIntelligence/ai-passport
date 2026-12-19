// main/nil_backlight.c - see nil_backlight.h.
#include "nil_backlight.h"

#include <stdbool.h>

static const uint8_t ACTIVE_PCT[NIL_BACKLIGHT_LEVELS] = { 100, 50, 20 };
static const uint8_t IDLE_PCT[NIL_BACKLIGHT_LEVELS] = { 30, 15, 6 };

void nil_backlight_init(nil_backlight_t *b, uint8_t level, uint32_t idle_ms, uint32_t now_ms) {
    b->level = level < NIL_BACKLIGHT_LEVELS ? level : NIL_BACKLIGHT_MID;
    b->idle_ms = idle_ms;
    b->last_key_ms = now_ms;
}

void nil_backlight_key(nil_backlight_t *b, uint32_t now_ms) {
    b->last_key_ms = now_ms;
}

uint8_t nil_backlight_cycle(nil_backlight_t *b) {
    b->level = (uint8_t)((b->level + 1) % NIL_BACKLIGHT_LEVELS);
    return b->level;
}

uint8_t nil_backlight_percent(const nil_backlight_t *b, uint32_t now_ms) {
    bool idle = now_ms - b->last_key_ms >= b->idle_ms;
    return idle ? IDLE_PCT[b->level] : ACTIVE_PCT[b->level];
}
