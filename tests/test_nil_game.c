#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "nil_game.h"

static nil_game_t start(void) {
    nil_game_t g;
    nil_game_init(&g, 0x4A4F484E);
    nil_game_key(&g, NIL_GAME_KEY_UP);
    nil_game_tick(&g, 100);
    assert(!g.running && !g.lift && g.obstacle_x == 99);
    nil_game_key(&g, NIL_GAME_KEY_OK);
    assert(g.running && nil_game_take_cue(&g) == CUE_RUN);
    return g;
}

static void test_run(void) {
    nil_game_t g = start();
    unsigned passed = 0, seen = 0;
    static uint16_t pixels[NIL_GAME_W*NIL_GAME_H];
    // Jump about half a second before passing each obstacle, with uneven display timing.
    for (unsigned i = 0; i < 4000; i++) {
        if (g.obstacle_x <= 20 + g.speed * 46 / 100 && g.obstacle_x > 37 && !g.jump_ms) {
            nil_game_key(&g, NIL_GAME_KEY_OK);
            assert(nil_game_take_cue(&g) == CUE_JUMP);
            nil_game_key(&g, NIL_GAME_KEY_OK);
            assert(nil_game_take_cue(&g) == CUE_NONE);
            passed++;
            seen |= 1u << g.obstacle;
        }
        nil_game_tick(&g, 14 + (i*13)%40);
        if (i%5 == 0) nil_game_draw(&g, pixels);
        assert(g.running && !g.game_over);
    }
    assert(seen == 7 && passed > 70 && g.speed == 116 && g.score > 1000);
}

static void test_game_over(void) {
    nil_game_t g = start();
    for (int j=0; j<3; j++) {
        g.obstacle = (nil_obstacle_t)j;
        for (int i=0; i<20; i++) nil_game_tick(&g, 100);
        assert(g.game_over && !g.running && g.score > 0);
        assert(nil_game_take_cue(&g) == CUE_LOSS);
        uint16_t best = g.best;
        nil_game_tick(&g,100);
        assert(nil_game_take_cue(&g) == CUE_NONE);
        nil_game_key(&g,NIL_GAME_KEY_OK);
        assert(g.running && !g.game_over && g.score == 0 && g.best == best);
        assert(nil_game_take_cue(&g) == CUE_RUN);
    }
}

static void test_moves(void) {
    nil_game_t g = start();
    g.obstacle = GLIDER;
    g.obstacle_x = 37;
    nil_game_key(&g, NIL_GAME_KEY_DOWN);
    for (int i=0; i<6; i++) nil_game_tick(&g,100);
    assert(!g.duck_ms && g.running);
    nil_game_key(&g, NIL_GAME_KEY_OK);
    assert(nil_game_take_cue(&g) == CUE_JUMP);
    for (int i=0; i<9; i++) nil_game_tick(&g,100);
    nil_game_key(&g,NIL_GAME_KEY_UP);
    nil_game_tick(&g,30);
    assert(g.jump_ms && nil_game_take_cue(&g) == CUE_JUMP);
}

static void test_audio(void) {
    for (int k=CUE_RUN; k<=CUE_LOSS; k++) {
        int n = k==CUE_RUN ? GAME_LOOP : k==CUE_JUMP ? GAME_HOP : GAME_END;
        int peak = 0;
        for (int i=0; i<n; i++) {
            int v = abs(nil_game_sample((nil_game_cue_t)k,i));
            if (v>peak) peak=v;
        }
        assert(peak>2000 && peak<16000);
        assert(abs(nil_game_sample((nil_game_cue_t)k,n-1)) < 50);
    }
    assert(nil_game_sample(CUE_RUN,GAME_LOOP+223) == nil_game_sample(CUE_RUN,223));
}

int main(void) {
    test_run(); test_game_over(); test_moves(); test_audio();
    puts("test_nil_game: PASS");
}
