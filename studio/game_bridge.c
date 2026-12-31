// Small, dependency-free bridge between the badge game and the browser canvas.
#include "nil_game.h"

static nil_game_t game;
static uint16_t frame[NIL_GAME_W*NIL_GAME_H];
static int16_t pcm[GAME_LOOP]; // Browser-only staging area; the badge streams 10 ms blocks.
void init(void) { nil_game_init(&game, 0x4A4F484E); }
void reset(void) { nil_game_reset(&game); }
void key(int k) { nil_game_key(&game, (nil_game_key_t)k); }
int status(void) { return game.game_over ? 2 : game.running; }
int cue(void) { return nil_game_take_cue(&game); }
uint16_t *paint(uint32_t elapsed) {
    nil_game_tick(&game, elapsed);
    nil_game_draw(&game, frame);
    return frame;
}
int samples(int k) { return k == CUE_RUN ? GAME_LOOP : k == CUE_JUMP ? GAME_HOP : GAME_END; }
int16_t *sound(int k) {
    for (int i=0; i<samples(k); ++i) pcm[i] = nil_game_sample((nil_game_cue_t)k, i);
    return pcm;
}
