#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "nil_game_sound.h"

enum { NIL_GAME_W = 120, NIL_GAME_H = 160, NIL_GAME_FLOOR = 122 };
typedef enum { NIL_GAME_KEY_UP, NIL_GAME_KEY_DOWN, NIL_GAME_KEY_OK } nil_game_key_t;
typedef enum { CRYSTAL, DOUBLE_CRYSTAL, GLIDER } nil_obstacle_t;

typedef struct {
    bool running, game_over;
    nil_obstacle_t obstacle;
    nil_game_cue_t cue;
    int16_t obstacle_x, lift;
    uint16_t score, best, speed;
    uint16_t jump_ms, duck_ms, carry_ms, dust_ms;
    bool jump_queued;
    uint32_t seed, clock_ms, distance; // distance in thousandths of a logical pixel
} nil_game_t;

void nil_game_init(nil_game_t *game, uint32_t seed);
void nil_game_reset(nil_game_t *game);
void nil_game_key(nil_game_t *game, nil_game_key_t key);
void nil_game_tick(nil_game_t *game, uint32_t delta_ms);
nil_game_cue_t nil_game_take_cue(nil_game_t *game);
void nil_game_draw(const nil_game_t *game, uint16_t *pixels);
