#pragma once
#include <stdint.h>

typedef enum { CUE_NONE, CUE_RUN, CUE_JUMP, CUE_LOSS, CUE_STOP } nil_game_cue_t;
enum { GAME_RATE = 16000, GAME_BEAT = 7500, GAME_LOOP = GAME_BEAT*32,
       GAME_HOP = 2400, GAME_END = 6400 };
int16_t nil_game_sample(nil_game_cue_t cue, unsigned index);
