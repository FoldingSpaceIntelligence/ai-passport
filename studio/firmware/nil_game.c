#include "nil_game.h"

// 10 ms simulation steps keep jumps and narrow obstacles independent of display FPS.
enum { STEP = 10, FLIGHT = 920, PEAK = 40, START_SPEED = 64, MAX_SPEED = 116 };

void nil_game_reset(nil_game_t *g) {
    *g = (nil_game_t){ .seed = g->seed, .best = g->best, .speed = START_SPEED, .obstacle_x = 99 };
}

void nil_game_init(nil_game_t *g, uint32_t seed) {
    g->seed = seed;
    g->best = 0;
    nil_game_reset(g);
}

void nil_game_key(nil_game_t *g, nil_game_key_t key) {
    if (!g->running) {
        if (key != NIL_GAME_KEY_OK) return;
        if (g->game_over) nil_game_reset(g);
        g->running = true;
        g->cue = CUE_RUN;
        g->dust_ms = 140;
    } else if (key == NIL_GAME_KEY_DOWN) {
        if (!g->jump_ms) g->duck_ms = 580;
    } else if (!g->jump_ms) {
        g->duck_ms = 0;
        g->jump_ms = STEP;
        g->cue = CUE_JUMP;
        g->dust_ms = 160;
    } else if (g->jump_ms >= FLIGHT - 90) {
        g->jump_queued = true;
    }
}

nil_game_cue_t nil_game_take_cue(nil_game_t *g) {
    nil_game_cue_t cue = g->cue;
    g->cue = CUE_NONE;
    return cue;
}

static void step(nil_game_t *g) {
    g->clock_ms += STEP;
    if (!g->running) return;
    if (g->duck_ms) g->duck_ms -= STEP;
    if (g->dust_ms) g->dust_ms -= STEP;
    if (g->jump_ms) {
        g->jump_ms += STEP;
        if (g->jump_ms >= FLIGHT) {
            g->jump_ms = g->jump_queued ? STEP : 0;
            if (g->jump_queued) g->cue = CUE_JUMP;
            g->jump_queued = false;
            g->dust_ms = 160;
        }
        int t = g->jump_ms;
        g->lift = 4 * PEAK * t * (FLIGHT - t) / (FLIGHT * FLIGHT);
    }
    uint32_t prev = g->distance / 1000;
    g->distance += g->speed * STEP;
    uint32_t pixels = g->distance / 1000;
    g->obstacle_x -= (int)(pixels - prev);
    g->score = (pixels / 8 > 9999) ? 9999 : pixels / 8;
    if (g->score > g->best) g->best = g->score;
    g->speed = START_SPEED + g->score / 6;
    if (g->speed > MAX_SPEED) g->speed = MAX_SPEED;
    if (g->obstacle_x < -18) {
        g->seed = g->seed * 1664525u + 1013904223u;
        g->obstacle = (nil_obstacle_t)((g->seed >> 16) % 3);
        g->obstacle_x = 120 + ((g->seed >> 8) % 20);
    }
    // Ignore the scarf, trailing tail and outermost points of the crystals.
    int right = g->obstacle_x + (g->obstacle == DOUBLE_CRYSTAL ? 15 : 11);
    int top = g->lift + (g->duck_ms ? 10 : 18);
    int height = g->obstacle == GLIDER ? 19 : (g->obstacle == CRYSTAL ? 14 : 11);
    if (right > 19 && g->obstacle_x + 2 < 34 && g->lift < height &&
        (g->obstacle != GLIDER || top > 12)) {
        g->game_over = true;
        g->cue = CUE_LOSS;
        g->running = false;
    }
}

void nil_game_tick(nil_game_t *g, uint32_t delta_ms) {
    if (g->game_over) return;
    // No catch-up deaths after a slow frame or a backgrounded browser tab.
    g->carry_ms += delta_ms > 120 ? 120 : delta_ms;
    while (g->carry_ms >= STEP && !g->game_over) {
        g->carry_ms -= STEP;
        step(g);
    }
}
