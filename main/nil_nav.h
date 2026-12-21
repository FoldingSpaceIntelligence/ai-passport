// main/nil_nav.h - Nil Passport page and key state machine (pure logic, host-tested).
//
// Keys:
//   Card    UP/DOWN play the avatar; long UP cycles the screen brightness; OK
//           starts or stops recording; long OK opens the recording list; long
//           DOWN opens the Agent inbox.
//   List    UP/DOWN select; OK opens the recording; long OK opens todos.
//   Todo    UP/DOWN select; OK toggles the check mark; long OK opens the card.
//   Detail  UP/DOWN select an action; OK runs it; long OK returns to the list.
//   Reader  UP/DOWN turn the page (OK also turns forward); long OK returns to the detail.
//   Wi-Fi   long DOWN forgets the saved network; long OK returns to the card.
//   Inbox   UP/DOWN select; OK opens the notice; long OK returns to the card.
//   Notice  OK acknowledges receipt; long OK returns to the inbox.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    NIL_PAGE_CARD = 0,
    NIL_PAGE_LIST,
    NIL_PAGE_DETAIL,
    NIL_PAGE_READER,
    NIL_PAGE_NET,
    NIL_PAGE_TODO,
    NIL_PAGE_INBOX,
    NIL_PAGE_INBOX_DETAIL,
} nil_page_t;

typedef enum {
    NIL_KEY_UP = 0,
    NIL_KEY_DOWN,
    NIL_KEY_OK,
    NIL_KEY_OK_LONG,
    NIL_KEY_UP_LONG,
    NIL_KEY_DOWN_LONG,
} nil_key_t;

typedef enum {
    NIL_ACTION_PLAY_PAUSE = 0,
    NIL_ACTION_BACK_15,
    NIL_ACTION_FORWARD_15,
    NIL_ACTION_SUMMARY,
    NIL_ACTION_TRANSCRIPT,
    NIL_ACTION_DELETE,
    NIL_ACTION_COUNT,
} nil_action_t;

typedef enum {
    NIL_EFFECT_NONE = 0,
    NIL_EFFECT_AVATAR_PLAY,     // card: play the avatar once
    NIL_EFFECT_RECORD_TOGGLE,   // card: start or stop recording
    NIL_EFFECT_SHOW_CARD,       // page changed to the card (from todos)
    NIL_EFFECT_SHOW_LIST,       // page changed to the list (from the card)
    NIL_EFFECT_LIST_MOVED,      // list selection changed
    NIL_EFFECT_OPEN_CLIP,       // page changed to the detail of `index`
    NIL_EFFECT_CLOSE_CLIP,      // page changed from the detail back to the list
    NIL_EFFECT_ACTION_MOVED,    // detail action selection changed
    NIL_EFFECT_RUN_ACTION,      // run `action` on the open clip
    NIL_EFFECT_BRIGHTNESS,      // card: switch to the next brightness level
    NIL_EFFECT_OPEN_READER,     // page changed from the detail to the reader (`action` says which text)
    NIL_EFFECT_READER_PREV,     // reader: previous page
    NIL_EFFECT_READER_NEXT,     // reader: next page
    NIL_EFFECT_CLOSE_READER,    // page changed from the reader back to the detail
    NIL_EFFECT_OPEN_NET,        // page changed from the card to Wi-Fi setup
    NIL_EFFECT_CLOSE_NET,       // page changed from Wi-Fi setup back to the card
    NIL_EFFECT_NET_FORGET,      // Wi-Fi setup: forget the saved network
    NIL_EFFECT_OPEN_TODO,
    NIL_EFFECT_TODO_MOVED,
    NIL_EFFECT_TODO_CHECK,
    NIL_EFFECT_OPEN_INBOX,
    NIL_EFFECT_INBOX_MOVED,
    NIL_EFFECT_OPEN_INBOX_ITEM,
    NIL_EFFECT_INBOX_ACK,
    NIL_EFFECT_CLOSE_INBOX_ITEM,
} nil_effect_t;

typedef struct {
    nil_page_t page;
    uint16_t count;      // recordings in the list
    uint16_t index;      // selected recording
    uint16_t todo_count;
    uint16_t todo_index;
    uint16_t inbox_count;
    uint16_t inbox_index;
    uint8_t action;      // selected detail action (nil_action_t)
    bool recording;
} nil_nav_t;

void nil_nav_init(nil_nav_t *n);
nil_effect_t nil_nav_key(nil_nav_t *n, nil_key_t key);

// Update the number of recordings (after a scan or delete) and keep the selection valid.
void nil_nav_set_count(nil_nav_t *n, uint16_t count);
void nil_nav_set_todo_count(nil_nav_t *n, uint16_t count);
void nil_nav_set_inbox_count(nil_nav_t *n, uint16_t count);

// The open clip was deleted: return to the list with the selection kept in range.
void nil_nav_clip_deleted(nil_nav_t *n, uint16_t new_count);

// First list row to draw so that `index` is visible in a window of `rows` rows.
uint16_t nil_nav_list_top(uint16_t index, uint16_t count, uint16_t rows);

// Move a playback position by delta_s seconds, clamped to [0, data_bytes] and
// aligned to whole samples.
uint32_t nil_clip_seek(uint32_t pos_bytes, int32_t delta_s, uint32_t data_bytes,
                       uint32_t bytes_per_sec, uint32_t bytes_per_sample);
