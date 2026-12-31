#include <assert.h>
#include "badge.h"

static void click(badge_t *b) {
    badge_input(b, OK_PRESS);
    badge_input(b, OK_RELEASE);
}

int main(void) {
    badge_t b;
    badge_init(&b);
    for (int cycle = 0; cycle < 25; ++cycle) {
        assert(b.page == CARD_ZH);
        badge_input(&b, DOWN_PRESS);
        assert(b.page == CARD_EN);
        badge_input(&b, UP_PRESS);
        assert(b.page == WECHAT && !b.high_contrast);
        badge_input(&b, DOWN_PRESS);
        assert(b.high_contrast);
        badge_input(&b, UP_PRESS);
        assert(b.page == XHS && !b.high_contrast);
        badge_input(&b, UP_PRESS);
        assert(b.page == CARD_ZH);
        badge_input(&b, UP_PRESS);
        click(&b);
        assert(b.page == CARD_ZH);
        if (cycle % 2) badge_input(&b, DOWN_PRESS);
        click(&b);
        assert(b.page == GAME && !b.game.running);
        click(&b);
        assert(b.game.running && nil_game_take_cue(&b.game) == CUE_RUN);
        badge_input(&b, OK_PRESS);
        assert(b.game.jump_ms && nil_game_take_cue(&b.game) == CUE_JUMP);
        badge_input(&b, OK_RELEASE);
        for (int i = 0; i < 180 && !b.game.game_over; ++i) nil_game_tick(&b.game, 40);
        assert(b.game.game_over && nil_game_take_cue(&b.game) == CUE_LOSS);
        click(&b);
        assert(b.game.running);
        badge_input(&b, OK_PRESS);
        badge_input(&b, OK_HOLD);
        badge_input(&b, OK_RELEASE);
        assert(b.page == CARD_ZH && !b.game.running);
        badge_input(&b, OK_PRESS);
        badge_input(&b, OK_HOLD);
        badge_input(&b, OK_RELEASE);
        assert(b.page == CARD_ZH);
    }
}
