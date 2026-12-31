#include "badge.h"

void badge_init(badge_t *b) {
    *b = (badge_t){ .page = CARD_ZH };
    nil_game_init(&b->game, 0x4A4F484E);
}

void badge_input(badge_t *b, badge_event_t e) {
    // Running jumps are immediate. Elsewhere wait for release, not the BSP's
    // delayed single-click, so two quick presses are never coalesced.
    if (e == OK_HOLD) {
        b->pending_ok = b->high_contrast = false;
        b->page = CARD_ZH;
        nil_game_reset(&b->game);
        return;
    }
    if (e == OK_PRESS) {
        b->pending_ok = !(b->page == GAME && b->game.running);
        if (!b->pending_ok) nil_game_key(&b->game, NIL_GAME_KEY_OK);
        return;
    }
    if (e == OK_RELEASE) {
        if (!b->pending_ok) return;
        b->pending_ok = false;
    }
    switch (b->page) {
    case CARD_ZH:
    case CARD_EN:
        if (e == UP_PRESS) b->page = WECHAT;
        else if (e == DOWN_PRESS) b->page = b->page == CARD_ZH ? CARD_EN : CARD_ZH;
        else {
            nil_game_reset(&b->game);
            b->page = GAME;
        }
        break;
    case WECHAT:
    case XHS:
        if (e == DOWN_PRESS) b->high_contrast = !b->high_contrast;
        else {
            b->page = (b->page == WECHAT && e == UP_PRESS) ? XHS : CARD_ZH;
            b->high_contrast = false;
        }
        break;
    case GAME:
        nil_game_key(&b->game, e == DOWN_PRESS ? NIL_GAME_KEY_DOWN :
                     e == UP_PRESS ? NIL_GAME_KEY_UP : NIL_GAME_KEY_OK);
        break;
    }
}
