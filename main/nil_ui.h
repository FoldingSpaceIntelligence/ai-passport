// main/nil_ui.h - Nil Passport screens: card, recording list, and recording detail.
//
// Every function here touches LVGL objects: call it from the LVGL task or while
// holding bsp_lvgl_lock(). A periodic LVGL timer inside this module animates the
// avatar, the recording dot, playback progress, and the battery level.
#pragma once

#include "nil_nav.h"
#include "nil_store.h"
#include <stdbool.h>

typedef enum {
    NIL_TOAST_STORAGE_UNAVAILABLE = 0,
    NIL_TOAST_STORAGE_FULL,
    NIL_TOAST_RECORD_FAILED,
    NIL_TOAST_PLAY_FAILED,
    NIL_TOAST_DELETE_FAILED,
} nil_toast_t;

void nil_ui_init(void);

void nil_ui_show_card(void);
void nil_ui_avatar_play(void);
void nil_ui_set_recording(bool on);

// Draw the list page with `clips` (newest first) and the selection in `nav`.
void nil_ui_show_list(const nil_clip_t *clips, int count, const nil_nav_t *nav);

// Draw the detail page for `clip` with the action selection in `nav`.
void nil_ui_show_detail(const nil_clip_t *clip, const nil_nav_t *nav);
void nil_ui_update_actions(const nil_nav_t *nav);

void nil_ui_toast(nil_toast_t toast);

// Latest battery percentage (0..100) or -1 when unavailable; safe from any task.
void nil_ui_set_battery(int percent);
