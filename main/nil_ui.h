// main/nil_ui.h - Nil Passport screens: card, recording list, recording detail,
// minutes reader, todos and Wi-Fi setup.
//
// Every function here touches LVGL objects: call it from the LVGL task or while
// holding bsp_lvgl_lock(). A periodic LVGL timer inside this module animates the
// avatar, the recording dot (or the clock while idle), playback progress, the
// battery level (hidden on the card) and the list-page Wi-Fi icon.
#pragma once

#include "nil_nav.h"
#include "nil_store.h"
#include "nil_inbox.h"
#include <stdbool.h>
#include <stdint.h>

// Reader text area: 13 Chinese characters by 12 lines of the 16 px font.
#define NIL_UI_READER_WIDTH 208
#define NIL_UI_READER_LINES 11

typedef enum {
    NIL_TOAST_STORAGE_UNAVAILABLE = 0,
    NIL_TOAST_STORAGE_FULL,
    NIL_TOAST_RECORD_FAILED,
    NIL_TOAST_RECORDING,
    NIL_TOAST_PLAY_FAILED,
    NIL_TOAST_DELETE_FAILED,
    NIL_TOAST_DELETE_BUSY,
    NIL_TOAST_BRIGHTNESS_HIGH,
    NIL_TOAST_BRIGHTNESS_MID,
    NIL_TOAST_BRIGHTNESS_LOW,
    NIL_TOAST_NET_FORGOTTEN,
    NIL_TOAST_NET_DONE,
    NIL_TOAST_TODO_SAVE_FAILED,
    NIL_TOAST_NO_LOCAL_AUDIO,
    NIL_TOAST_INBOX_ACK_SENT,
    NIL_TOAST_INBOX_ALREADY,
    NIL_TOAST_INBOX_BUSY,
} nil_toast_t;

void nil_ui_init(void);

void nil_ui_show_card(void);
void nil_ui_avatar_play(void);
void nil_ui_set_recording(bool on);

// Draw the list page with `clips` (newest first) and the selection in `nav`.
// A pinned status row appears while recording. Saved clips show the generated
// title or start date and time, plus the length and any pending processing step.
void nil_ui_show_list(const nil_clip_t *clips, int count, const nil_nav_t *nav);
void nil_ui_show_todos(const nil_todo_page_t *page, uint16_t selected, bool time_known);

// Agent Context Hub inbox. Items are supplied newest first by the nav index.
// `configured` distinguishes a disabled build from an empty inbox.
void nil_ui_show_inbox(const nil_inbox_t *inbox, const nil_nav_t *nav, bool configured);
void nil_ui_show_inbox_detail(const nil_inbox_item_t *item, const nil_nav_t *nav);
void nil_ui_set_inbox_hint(const nil_inbox_t *inbox, bool configured);

// Draw the detail page for `clip` with the action selection in `nav`.
void nil_ui_show_detail(const nil_clip_t *clip, const nil_nav_t *nav);
void nil_ui_update_actions(const nil_nav_t *nav);
// Refresh the detail title, duration and playback availability.
void nil_ui_set_detail_clip(const nil_clip_t *clip);
void nil_ui_update_playback(void);

// Show one reader page; pages == 0 shows `text` as a status message instead.
void nil_ui_show_reader(const char *title, const char *text, int page, int pages);
// Width callback for nil_reader (the reader font); call with the LVGL lock held.
int nil_ui_reader_width(void *ctx, uint32_t cp);

// Wi-Fi setup page, from nil_net_status().
void nil_ui_show_net(void);
void nil_ui_update_net(void);

void nil_ui_toast(nil_toast_t toast);

// Latest battery percentage (0..100) or -1 when unavailable.
void nil_ui_set_battery(int percent);
