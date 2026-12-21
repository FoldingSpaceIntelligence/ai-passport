// main/nil_nav.c - see nil_nav.h.
#include "nil_nav.h"

void nil_nav_init(nil_nav_t *n) {
    *n = (nil_nav_t){ .page = NIL_PAGE_CARD, .action = NIL_ACTION_PLAY_PAUSE };
}

static nil_effect_t card_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
    case NIL_KEY_DOWN:
        return NIL_EFFECT_AVATAR_PLAY;
    case NIL_KEY_OK:
        return NIL_EFFECT_RECORD_TOGGLE;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_LIST;
        return NIL_EFFECT_SHOW_LIST;
    case NIL_KEY_UP_LONG:
        return NIL_EFFECT_BRIGHTNESS;
    case NIL_KEY_DOWN_LONG:
        n->page = NIL_PAGE_INBOX;
        n->inbox_index = 0;
        return NIL_EFFECT_OPEN_INBOX;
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
        n->page = NIL_PAGE_TODO;
        n->todo_index = 0;
        return NIL_EFFECT_OPEN_TODO;
    case NIL_KEY_UP_LONG:
        break;
    case NIL_KEY_DOWN_LONG:
        if (n->recording) return NIL_EFFECT_NONE;
        n->page = NIL_PAGE_NET;
        return NIL_EFFECT_OPEN_NET;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t todo_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
        if (n->todo_index == 0) return NIL_EFFECT_NONE;
        n->todo_index--;
        return NIL_EFFECT_TODO_MOVED;
    case NIL_KEY_DOWN:
        if (n->todo_index + 1 >= n->todo_count) return NIL_EFFECT_NONE;
        n->todo_index++;
        return NIL_EFFECT_TODO_MOVED;
    case NIL_KEY_OK:
        return n->todo_count ? NIL_EFFECT_TODO_CHECK : NIL_EFFECT_NONE;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_CARD;
        return NIL_EFFECT_SHOW_CARD;
    case NIL_KEY_UP_LONG:
    case NIL_KEY_DOWN_LONG:
        break;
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
        if (n->action == NIL_ACTION_SUMMARY || n->action == NIL_ACTION_TRANSCRIPT) {
            n->page = NIL_PAGE_READER;
            return NIL_EFFECT_OPEN_READER;
        }
        return NIL_EFFECT_RUN_ACTION;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_LIST;
        return NIL_EFFECT_CLOSE_CLIP;
    case NIL_KEY_UP_LONG:
    case NIL_KEY_DOWN_LONG:
        break;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t reader_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
        return NIL_EFFECT_READER_PREV;
    case NIL_KEY_DOWN:
    case NIL_KEY_OK:
        return NIL_EFFECT_READER_NEXT;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_DETAIL;
        return NIL_EFFECT_CLOSE_READER;
    case NIL_KEY_UP_LONG:
    case NIL_KEY_DOWN_LONG:
        break;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t net_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_CARD;
        return NIL_EFFECT_CLOSE_NET;
    case NIL_KEY_DOWN_LONG:
        return NIL_EFFECT_NET_FORGET;
    case NIL_KEY_UP:
    case NIL_KEY_DOWN:
    case NIL_KEY_OK:
    case NIL_KEY_UP_LONG:
        break;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t inbox_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_UP:
        if (n->inbox_index == 0) return NIL_EFFECT_NONE;
        n->inbox_index--;
        return NIL_EFFECT_INBOX_MOVED;
    case NIL_KEY_DOWN:
        if (n->inbox_count == 0 || n->inbox_index + 1 >= n->inbox_count) return NIL_EFFECT_NONE;
        n->inbox_index++;
        return NIL_EFFECT_INBOX_MOVED;
    case NIL_KEY_OK:
        if (n->inbox_count == 0) return NIL_EFFECT_NONE;
        n->page = NIL_PAGE_INBOX_DETAIL;
        return NIL_EFFECT_OPEN_INBOX_ITEM;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_CARD;
        return NIL_EFFECT_SHOW_CARD;
    case NIL_KEY_UP_LONG:
    case NIL_KEY_DOWN_LONG:
        break;
    }
    return NIL_EFFECT_NONE;
}

static nil_effect_t inbox_detail_key(nil_nav_t *n, nil_key_t key) {
    switch (key) {
    case NIL_KEY_OK:
        return NIL_EFFECT_INBOX_ACK;
    case NIL_KEY_OK_LONG:
        n->page = NIL_PAGE_INBOX;
        return NIL_EFFECT_CLOSE_INBOX_ITEM;
    case NIL_KEY_UP:
    case NIL_KEY_DOWN:
    case NIL_KEY_UP_LONG:
    case NIL_KEY_DOWN_LONG:
        break;
    }
    return NIL_EFFECT_NONE;
}

nil_effect_t nil_nav_key(nil_nav_t *n, nil_key_t key) {
    switch (n->page) {
    case NIL_PAGE_CARD:   return card_key(n, key);
    case NIL_PAGE_LIST:   return list_key(n, key);
    case NIL_PAGE_DETAIL: return detail_key(n, key);
    case NIL_PAGE_READER: return reader_key(n, key);
    case NIL_PAGE_NET:    return net_key(n, key);
    case NIL_PAGE_TODO:   return todo_key(n, key);
    case NIL_PAGE_INBOX:  return inbox_key(n, key);
    case NIL_PAGE_INBOX_DETAIL: return inbox_detail_key(n, key);
    }
    return NIL_EFFECT_NONE;
}

void nil_nav_set_count(nil_nav_t *n, uint16_t count) {
    n->count = count;
    if (count == 0) {
        n->index = 0;
        if (n->page == NIL_PAGE_DETAIL || n->page == NIL_PAGE_READER) n->page = NIL_PAGE_LIST;
    } else if (n->index >= count) {
        n->index = count - 1;
    }
}

void nil_nav_set_todo_count(nil_nav_t *n, uint16_t count) {
    n->todo_count = count;
    if (count == 0) n->todo_index = 0;
    else if (n->todo_index >= count) n->todo_index = count - 1;
}

void nil_nav_set_inbox_count(nil_nav_t *n, uint16_t count) {
    n->inbox_count = count;
    if (count == 0) {
        n->inbox_index = 0;
        if (n->page == NIL_PAGE_INBOX_DETAIL) n->page = NIL_PAGE_INBOX;
    } else if (n->inbox_index >= count) {
        n->inbox_index = count - 1;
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
