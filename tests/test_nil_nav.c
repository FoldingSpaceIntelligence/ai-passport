// Host test for main/nil_nav.c: Nil Passport key map, list window, and seeking.
#include <assert.h>
#include <stdio.h>

#include "nil_nav.h"

static void test_card(void) {
    nil_nav_t n;
    nil_nav_init(&n);
    assert(n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_AVATAR_PLAY);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_AVATAR_PLAY);
    assert(n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_RECORD_TOGGLE);
    assert(n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_UP_LONG) == NIL_EFFECT_BRIGHTNESS);
    assert(n.page == NIL_PAGE_CARD);

    // Long DOWN on the card opens the Agent inbox; long OK returns.
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_OPEN_INBOX && n.page == NIL_PAGE_INBOX);
    n.inbox_count = 2;
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_INBOX_MOVED && n.inbox_index == 1);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_INBOX_MOVED && n.inbox_index == 0);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_INBOX_ITEM && n.page == NIL_PAGE_INBOX_DETAIL);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_INBOX_ACK);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_INBOX_ITEM && n.page == NIL_PAGE_INBOX);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_CARD && n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_LIST && n.page == NIL_PAGE_LIST);
    // Wi-Fi setup: long DOWN on the recording list opens it, long DOWN inside forgets, long OK returns.
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_OPEN_NET && n.page == NIL_PAGE_NET);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_NET_FORGET && n.page == NIL_PAGE_NET);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_NET && n.page == NIL_PAGE_CARD);

    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_LIST && n.page == NIL_PAGE_LIST);
}

static void test_recording_navigation(void) {
    nil_nav_t n;
    nil_nav_init(&n);
    n.recording = true;
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_OPEN_INBOX && n.page == NIL_PAGE_INBOX);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_CARD && n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_LIST && n.page == NIL_PAGE_LIST);
    // The pinned status row contributes no selectable recording.
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_NONE && n.page == NIL_PAGE_LIST);

    nil_nav_set_count(&n, 4);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_LIST_MOVED && n.index == 1);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_CLIP && n.page == NIL_PAGE_DETAIL);
    n.action = NIL_ACTION_SUMMARY;
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_READER && n.page == NIL_PAGE_READER);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_READER && n.page == NIL_PAGE_DETAIL);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_CLIP && n.page == NIL_PAGE_LIST);
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_NONE && n.page == NIL_PAGE_LIST);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_OPEN_TODO && n.page == NIL_PAGE_TODO);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_CARD && n.page == NIL_PAGE_CARD);
    assert(n.recording);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_RECORD_TOGGLE);
}

static void test_inbox_count_clamp(void) {
    nil_nav_t n;
    nil_nav_init(&n);
    nil_nav_key(&n, NIL_KEY_DOWN_LONG);
    nil_nav_set_inbox_count(&n, 3);
    nil_nav_key(&n, NIL_KEY_DOWN);
    nil_nav_key(&n, NIL_KEY_DOWN);
    assert(n.inbox_index == 2);
    nil_nav_key(&n, NIL_KEY_OK);
    assert(n.page == NIL_PAGE_INBOX_DETAIL);
    nil_nav_set_inbox_count(&n, 1);
    assert(n.inbox_index == 0 && n.page == NIL_PAGE_INBOX_DETAIL);
    nil_nav_set_inbox_count(&n, 0);
    assert(n.inbox_index == 0 && n.page == NIL_PAGE_INBOX);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_NONE);
}

static void test_list_and_detail(void) {
    nil_nav_t n;
    nil_nav_init(&n);
    nil_nav_key(&n, NIL_KEY_OK_LONG);

    // The top-level cycle works even when the recording list is empty.
    assert(nil_nav_key(&n, NIL_KEY_UP_LONG) == NIL_EFFECT_NONE);   // card only
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_NONE && n.page == NIL_PAGE_LIST);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_OPEN_TODO && n.page == NIL_PAGE_TODO);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_CARD && n.page == NIL_PAGE_CARD);

    nil_nav_key(&n, NIL_KEY_OK_LONG);
    nil_nav_set_count(&n, 3);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_NONE && n.index == 0);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_LIST_MOVED && n.index == 1);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_LIST_MOVED && n.index == 2);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_NONE && n.index == 2);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_LIST_MOVED && n.index == 1);

    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_CLIP);
    assert(n.page == NIL_PAGE_DETAIL && n.action == NIL_ACTION_PLAY_PAUSE);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_ACTION_MOVED && n.action == NIL_ACTION_BACK_15);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_ACTION_MOVED && n.action == NIL_ACTION_FORWARD_15);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_ACTION_MOVED && n.action == NIL_ACTION_SUMMARY);

    // The reader: UP/DOWN/OK turn pages, long keys other than OK do nothing.
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_READER && n.page == NIL_PAGE_READER);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_READER_NEXT);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_READER_NEXT);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_READER_PREV);
    assert(nil_nav_key(&n, NIL_KEY_UP_LONG) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_READER && n.page == NIL_PAGE_DETAIL);
    assert(n.action == NIL_ACTION_SUMMARY);

    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_ACTION_MOVED && n.action == NIL_ACTION_TRANSCRIPT);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_OPEN_READER && n.page == NIL_PAGE_READER);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_READER && n.action == NIL_ACTION_TRANSCRIPT);

    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_ACTION_MOVED && n.action == NIL_ACTION_DELETE);
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_NONE && n.action == NIL_ACTION_DELETE);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_RUN_ACTION && n.page == NIL_PAGE_DETAIL);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_CLOSE_CLIP && n.page == NIL_PAGE_LIST);
    assert(n.index == 1);

    // Reopening starts on play/pause again.
    nil_nav_key(&n, NIL_KEY_OK);
    nil_nav_key(&n, NIL_KEY_DOWN);
    nil_nav_key(&n, NIL_KEY_OK_LONG);
    nil_nav_key(&n, NIL_KEY_OK);
    assert(n.action == NIL_ACTION_PLAY_PAUSE);

    // Deleting the last row keeps the selection in range.
    n.index = 2;
    nil_nav_clip_deleted(&n, 2);
    assert(n.page == NIL_PAGE_LIST && n.index == 1 && n.count == 2);
    nil_nav_clip_deleted(&n, 0);
    assert(n.page == NIL_PAGE_LIST && n.index == 0 && n.count == 0);

    // A rescan that empties the list leaves the reader as well.
    n.page = NIL_PAGE_READER;
    n.count = 1;
    nil_nav_set_count(&n, 0);
    assert(n.page == NIL_PAGE_LIST);
}

static void test_list_window(void) {
    assert(nil_nav_list_top(0, 3, 4) == 0);
    assert(nil_nav_list_top(2, 3, 4) == 0);
    assert(nil_nav_list_top(3, 10, 4) == 0);
    assert(nil_nav_list_top(4, 10, 4) == 1);
    assert(nil_nav_list_top(9, 10, 4) == 6);
    assert(nil_nav_list_top(12, 10, 4) == 6);
    assert(nil_nav_list_top(5, 10, 0) == 0);
}

static void test_todos(void) {
    nil_nav_t n;
    nil_nav_init(&n);
    nil_nav_key(&n, NIL_KEY_OK_LONG);
    nil_nav_set_count(&n, 3);
    nil_nav_key(&n, NIL_KEY_DOWN);
    assert(nil_nav_key(&n, NIL_KEY_DOWN_LONG) == NIL_EFFECT_OPEN_NET && n.page == NIL_PAGE_NET);
    n.page = NIL_PAGE_LIST;
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_OPEN_TODO);
    assert(n.page == NIL_PAGE_TODO && n.index == 1 && n.todo_index == 0);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_NONE);
    nil_nav_set_todo_count(&n, 5);
    for (uint16_t i = 1; i <= 4; i++) {
        assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_TODO_MOVED && n.todo_index == i);
    }
    assert(nil_nav_key(&n, NIL_KEY_DOWN) == NIL_EFFECT_NONE);
    assert(nil_nav_key(&n, NIL_KEY_OK) == NIL_EFFECT_TODO_CHECK && n.page == NIL_PAGE_TODO);
    assert(nil_nav_key(&n, NIL_KEY_UP) == NIL_EFFECT_TODO_MOVED && n.todo_index == 3);
    nil_nav_set_todo_count(&n, 2);
    assert(n.todo_index == 1);
    nil_nav_set_todo_count(&n, 0);
    assert(n.todo_index == 0);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_CARD && n.page == NIL_PAGE_CARD);
    assert(nil_nav_key(&n, NIL_KEY_OK_LONG) == NIL_EFFECT_SHOW_LIST && n.page == NIL_PAGE_LIST);
    assert(n.index == 1);
}

static void test_seek(void) {
    const uint32_t bps = 16000;           // 8 kHz, 16-bit mono
    const uint32_t total = 65 * bps;      // 1:05
    assert(nil_clip_seek(0, 15, total, bps, 2) == 15 * bps);
    assert(nil_clip_seek(10 * bps, -15, total, bps, 2) == 0);
    assert(nil_clip_seek(60 * bps, 15, total, bps, 2) == total);
    assert(nil_clip_seek(30 * bps + 1, -15, total, bps, 2) == 15 * bps);   // sample aligned
    assert(nil_clip_seek(total, -15, total, bps, 2) == 50 * bps);
}

int main(void) {
    test_card();
    test_recording_navigation();
    test_list_and_detail();
    test_list_window();
    test_todos();
    test_inbox_count_clamp();
    test_seek();
    puts("test_nil_nav: PASS");
    return 0;
}
