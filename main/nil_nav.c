// main/nil_nav.c - see nil_nav.h.
#include "nil_nav.h"

void nil_nav_init(nil_nav_t *n) {
    n->page = NIL_PAGE_CARD;
    n->count = 0;
    n->index = 0;
    n->action = NIL_ACTION_PLAY_PAUSE;
    n->recording = false;
}

static nil_effect_t card_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
    case NIL_KEY_DOWN:
        return NIL_EFFECT_AVATAR_PLAY;
    case NIL_KEY_OK:
        if (n->recording) return NIL_EFFECT_NONE;
        n->page = NIL_PAGE_LIST;
        return NIL_EFFECT_SHOW_LIST;
    case NIL_KEY_OK_LONG:
        return NIL_EFFECT_RECORD_TOGGLE;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t list_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
        if (n->index == 0) return NIL_EFFECT_NONE;
        n->index--;
        return NIL_EFFECT_LIST_MOVED;
    case NIL_KEY_DOWN:
        if (n->count == 0 || n->index + 1 >= n->count) return NIL_EFFECT_NONE;
        n->index++;
        return NIL_EFFECT_LIST_MOVED;
    case NIL_KEY_OK:
        if (n->count == 0) return NIL_EFFECT_NONE;
        n->page = NIL_PAGE_DETAIL;
        n->action = NIL_ACTION_PLAY_PAUSE;
        return NIL_EFFECT_OPEN_CLIP;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_CARD;
        return NIL_EFFECT_SHOW_CARD;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t detail_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
        if (n->action == 0) return NIL_EFFECT_NONE;
        n->action--;
        return NIL_EFFECT_ACTION_MOVED;
    case NIL_KEY_DOWN:
        if (n->action + 1 >= NIL_ACTION_COUNT) return NIL_EFFECT_NONE;
        n->action++;
        return NIL_EFFECT_ACTION_MOVED;
    case NIL_KEY_OK:
        return NIL_EFFECT_RUN_ACTION;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_LIST;
        return NIL_EFFECT_CLOSE_CLIP;
    }
    return NIL_EFFECT_NONE;
}

nil_effect_t nil_nav_key(nil_nav_t *n, nil_key_t key) {
    switch (n->page) {
    case NIL_PAGE_CARD:   return card_key(n, key);
    case NIL_PAGE_LIST:   return list_key(n, key);
    case NIL_PAGE_DETAIL: return detail_key(n, key);
    }
    return NIL_EFFECT_NONE;
}

void nil_nav_set_count(nil_nav_t *n, uint16_t count) {
    n->count = count;
    if (count == 0) {
        n->index = 0;
        if (n->page == NIL_PAGE_DETAIL) n->page = NIL_PAGE_LIST;
    } else if (n->index >= count) {
        n->index = count - 1;
    }
}

void nil_nav_clip_deleted(nil_nav_t *n, uint16_t new_count) {
    n->page = NIL_PAGE_LIST;
    n->action = NIL_ACTION_PLAY_PAUSE;
    nil_nav_set_count(n, new_count);
}

uint16_t nil_nav_list_top(uint16_t index, uint16_t count, uint16_t rows) {
    if (rows == 0 || count <= rows) return 0;
    if (index >= count) index = count - 1;
    uint16_t top = index >= rows ? (uint16_t)(index - rows + 1) : 0;
    if (top + rows > count) top = count - rows;
    return top;
}

uint32_t nil_clip_seek(uint32_t pos_bytes, int32_t delta_s, uint32_t data_bytes,
                       uint32_t bytes_per_sec, uint32_t bytes_per_sample) {
    int64_t pos = (int64_t)pos_bytes + (int64_t)delta_s * bytes_per_sec;
    if (pos < 0) pos = 0;
    if (pos > data_bytes) pos = data_bytes;
    if (bytes_per_sample > 1) pos -= pos % bytes_per_sample;
    return (uint32_t)pos;
}
