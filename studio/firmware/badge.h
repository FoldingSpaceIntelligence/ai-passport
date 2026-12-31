#pragma once
#include "nil_game.h"

typedef enum { CARD_ZH, CARD_EN, WECHAT, XHS, GAME } badge_page_t;
typedef enum { UP_PRESS, DOWN_PRESS, OK_PRESS, OK_RELEASE, OK_HOLD } badge_event_t;
typedef struct {
    badge_page_t page;
    bool high_contrast, pending_ok;
    nil_game_t game;
} badge_t;

void badge_init(badge_t *b);
void badge_input(badge_t *b, badge_event_t e);
