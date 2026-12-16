// main/nil_ui.c - see nil_ui.h. Layout follows the approved 240x320 prototype (v1).
#include "nil_ui.h"
#include "nil_audio.h"
#include "nil_avatar.h"
#include "nil_avatar_clip.h"
#include "nil_fonts.h"

#include "esp_log.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>

// Avatar clips: tools/nil_make_avatar.py -> main/assets/nil_avatar_clips.bin
#define NIL_AVATAR_W        192
#define NIL_AVATAR_H        192
#define NIL_AVATAR_FRAME_MS 125
#define NIL_AVATAR_IDLE_MS  30000
#define NIL_AVATAR_FRAME_BYTES (NIL_AVATAR_W * NIL_AVATAR_H * 2)

extern const uint8_t nil_avatar_clips_start[] asm("_binary_nil_avatar_clips_bin_start");
extern const uint8_t nil_avatar_clips_end[] asm("_binary_nil_avatar_clips_bin_end");

static const char *TAG = "nil_ui";

#define COLOR_BG      0x101114
#define COLOR_BLACK   0x07080A
#define COLOR_INK     0xF6F1EA
#define COLOR_ROLE    0xEFE4DC
#define COLOR_MUTED   0xB7AEA4
#define COLOR_LINE    0x2A2C31
#define COLOR_RED     0xE23A32
#define COLOR_RED_DIM 0x3A1818
#define COLOR_SELECT  0x241416
#define COLOR_TRACK   0x2C2E33
#define COLOR_ACTION  0xDDD6CE

#define LIST_ROWS   4
#define ROW_H       52
#define HEAD_H      44
#define TICK_MS     40
#define TOAST_MS    2500

static const char *const ACTION_LABELS[NIL_ACTION_COUNT] = {
    "播放", "倒退 15 秒", "快进 15 秒", "删除这条录音",
};

static const char *const TOAST_TEXT[] = {
    [NIL_TOAST_STORAGE_UNAVAILABLE] = "存储不可用",
    [NIL_TOAST_STORAGE_FULL] = "存储空间已满",
    [NIL_TOAST_RECORD_FAILED] = "录音失败",
    [NIL_TOAST_PLAY_FAILED] = "播放失败",
    [NIL_TOAST_DELETE_FAILED] = "删除失败",
};

static uint8_t s_avatar_buf[NIL_AVATAR_FRAME_BYTES] __attribute__((aligned(4)));
static lv_image_dsc_t s_avatar_dsc;
static nil_clips_t s_clips;
static nil_clip_player_t s_player;
static bool s_clips_ok;
static nil_avatar_t s_avatar;
static uint16_t s_shown_clip, s_shown_frame;

static lv_obj_t *s_scr;
static lv_obj_t *s_card, *s_list, *s_detail;
static lv_obj_t *s_avatar_img, *s_dot, *s_toast, *s_detail_toast, *s_battery;
static lv_obj_t *s_list_count, *s_list_empty;
static lv_obj_t *s_rows[LIST_ROWS], *s_row_title[LIST_ROWS], *s_row_meta[LIST_ROWS];
static lv_obj_t *s_clip_title, *s_time, *s_total, *s_bar_fill;
static lv_obj_t *s_actions[NIL_ACTION_COUNT], *s_action_labels[NIL_ACTION_COUNT];

static nil_page_t s_page = NIL_PAGE_CARD;
static bool s_recording;
static uint32_t s_toast_until;
static uint32_t s_clip_bytes;
static uint32_t s_last_pos = UINT32_MAX;
static int s_last_playing = -1;
static volatile int s_battery_pct = -1;
static int s_battery_shown = -2;

static void fmt_time(char *buf, size_t len, uint32_t seconds) {
    snprintf(buf, len, "%u:%02u", (unsigned)(seconds / 60), (unsigned)(seconds % 60));
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *page(void) {
    lv_obj_t *p = box(s_scr, 0, 0, 240, 320, COLOR_BG);
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
    return p;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *str) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, str);
    return l;
}

static void header(lv_obj_t *parent, const char *right, lv_obj_t **right_out) {
    lv_obj_t *title = text(parent, &nil_font_18, COLOR_INK, "录音");
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 16, HEAD_H - 28);
    lv_obj_t *r = text(parent, &nil_font_14, COLOR_MUTED, right);
    lv_obj_align(r, LV_ALIGN_TOP_RIGHT, -16, HEAD_H - 24);
    if (right_out) *right_out = r;
    box(parent, 0, HEAD_H, 240, 1, COLOR_LINE);
}

// ---------------------------------------------------------------- card
static void dot_anim(void *obj, int32_t v) {
    lv_obj_set_style_transform_scale((lv_obj_t *)obj, v, 0);
}

static void build_card(void) {
    // One background colour for the whole card; the avatar frames are baked
    // onto the same colour, so only the head shows.
    s_card = page();
    lv_obj_set_style_bg_color(s_card, lv_color_hex(COLOR_BLACK), 0);
    s_clips_ok = nil_clips_open(&s_clips, nil_avatar_clips_start,
                                (size_t)(nil_avatar_clips_end - nil_avatar_clips_start)) &&
                 s_clips.width == NIL_AVATAR_W && s_clips.height == NIL_AVATAR_H;
    if (s_clips_ok) {
        nil_clip_player_init(&s_player, &s_clips, s_avatar_buf);
    } else {
        ESP_LOGE(TAG, "avatar clips invalid");
        memset(s_avatar_buf, 0, sizeof(s_avatar_buf));
    }
    s_avatar_dsc = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565,
            .w = NIL_AVATAR_W,
            .h = NIL_AVATAR_H,
            .stride = NIL_AVATAR_W * 2,
        },
        .data_size = NIL_AVATAR_FRAME_BYTES,
        .data = s_avatar_buf,
    };
    // Flush with the left and top edges of the panel.
    s_avatar_img = lv_image_create(s_card);
    lv_image_set_src(s_avatar_img, &s_avatar_dsc);
    lv_obj_set_pos(s_avatar_img, 0, 0);

    lv_obj_t *name = text(s_card, &lv_font_montserrat_28, COLOR_INK, "Nil");
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 206);
    lv_obj_t *role = text(s_card, &nil_font_14, COLOR_ROLE, "清华CS硕士｜空间折叠合伙人");
    lv_obj_align(role, LV_ALIGN_TOP_MID, 0, 244);

    s_toast = text(s_card, &nil_font_14, COLOR_RED, "");
    lv_obj_align(s_toast, LV_ALIGN_TOP_MID, 0, 268);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);

    s_dot = box(s_card, 114, 320 - 14 - 12, 12, 12, COLOR_RED);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_color(s_dot, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_shadow_spread(s_dot, 3, 0);
    lv_obj_set_style_shadow_opa(s_dot, LV_OPA_30, 0);
    lv_obj_set_style_transform_pivot_x(s_dot, 6, 0);
    lv_obj_set_style_transform_pivot_y(s_dot, 6, 0);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- list
static void build_list(void) {
    s_list = page();
    header(s_list, "0", &s_list_count);
    for (int i = 0; i < LIST_ROWS; i++) {
        lv_obj_t *row = box(s_list, 0, HEAD_H + 7 + i * ROW_H, 240, ROW_H, COLOR_BG);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(row, 3, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(COLOR_BG), 0);
        s_row_title[i] = text(row, &nil_font_18, COLOR_INK, "");
        lv_obj_set_pos(s_row_title[i], 16, 7);
        s_row_meta[i] = text(row, &lv_font_montserrat_14, COLOR_MUTED, "");
        lv_obj_set_pos(s_row_meta[i], 16, 31);
        s_rows[i] = row;
    }
    s_list_empty = text(s_list, &nil_font_14, COLOR_MUTED, "还没有录音\n在工牌页长按确定开始录音");
    lv_obj_set_style_text_align(s_list_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(s_list_empty, 6, 0);
    lv_obj_align(s_list_empty, LV_ALIGN_TOP_MID, 0, 120);
}

// ---------------------------------------------------------------- detail
static void build_detail(void) {
    s_detail = page();
    header(s_detail, "长按确定返回", NULL);
    s_clip_title = text(s_detail, &nil_font_18, COLOR_INK, "");
    lv_obj_set_pos(s_clip_title, 16, 58);
    s_time = text(s_detail, &lv_font_montserrat_20, COLOR_INK, "0:00");
    lv_obj_set_pos(s_time, 16, 88);
    s_total = text(s_detail, &lv_font_montserrat_14, COLOR_MUTED, "/ 0:00");
    lv_obj_align_to(s_total, s_time, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -2);

    lv_obj_t *track = box(s_detail, 16, 120, 208, 4, COLOR_TRACK);
    lv_obj_set_style_radius(track, 2, 0);
    s_bar_fill = box(track, 0, 0, 0, 4, COLOR_RED);
    lv_obj_set_style_radius(s_bar_fill, 2, 0);

    for (int i = 0; i < NIL_ACTION_COUNT; i++) {
        lv_obj_t *a = box(s_detail, 16, 136 + i * 36, 208, 34, COLOR_BG);
        lv_obj_set_style_radius(a, 8, 0);
        s_action_labels[i] = text(a, &nil_font_14, COLOR_ACTION, ACTION_LABELS[i]);
        lv_obj_align(s_action_labels[i], LV_ALIGN_LEFT_MID, 10, 0);
        s_actions[i] = a;
    }
    s_detail_toast = text(s_detail, &nil_font_14, COLOR_RED, "");
    lv_obj_align(s_detail_toast, LV_ALIGN_TOP_MID, 0, 286);
    lv_obj_add_flag(s_detail_toast, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- periodic update
static void update_detail_progress(void) {
    bool playing = nil_audio_is_playing();
    uint32_t pos = nil_audio_pos_bytes();
    if (pos > s_clip_bytes) pos = s_clip_bytes;
    if (pos == s_last_pos && (int)playing == s_last_playing) return;
    if (pos / NIL_STORE_BYTES_PER_SEC != s_last_pos / NIL_STORE_BYTES_PER_SEC ||
        s_last_pos == UINT32_MAX) {
        char buf[16];
        fmt_time(buf, sizeof(buf), pos / NIL_STORE_BYTES_PER_SEC);
        lv_label_set_text(s_time, buf);
        lv_obj_align_to(s_total, s_time, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -2);
    }
    int32_t w = s_clip_bytes ? (int32_t)((uint64_t)pos * 208 / s_clip_bytes) : 0;
    lv_obj_set_width(s_bar_fill, w);
    if ((int)playing != s_last_playing) {
        lv_label_set_text(s_action_labels[NIL_ACTION_PLAY_PAUSE], playing ? "暂停" : "播放");
    }
    s_last_pos = pos;
    s_last_playing = playing;
}

static void show_avatar_frame(uint16_t clip, uint16_t frame) {
    if (!s_clips_ok) return;
    // Every clip's frame 0 is the shared rest frame.
    if (frame == 0 && s_shown_frame == 0) return;
    if (clip == s_shown_clip && frame == s_shown_frame) return;
    nil_clip_player_seek(&s_player, clip, frame);
    s_shown_clip = s_player.clip;
    s_shown_frame = s_player.frame;
    lv_obj_invalidate(s_avatar_img);
}

static void tick_cb(lv_timer_t *t) {
    (void)t;
    uint32_t now = lv_tick_get();
    if (s_page == NIL_PAGE_CARD) {
        uint16_t frame = nil_avatar_update(&s_avatar, now);
        show_avatar_frame(s_avatar.clip, frame);
    } else if (s_page == NIL_PAGE_DETAIL) {
        update_detail_progress();
    }
    if (s_toast_until && (int32_t)(now - s_toast_until) >= 0) {
        lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_detail_toast, LV_OBJ_FLAG_HIDDEN);
        s_toast_until = 0;
    }
    int pct = s_battery_pct;
    if (pct != s_battery_shown) {
        if (pct < 0) {
            lv_obj_add_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_label_set_text_fmt(s_battery, "%d%%", pct);
            lv_obj_remove_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
        }
        s_battery_shown = pct;
    }
}

// ---------------------------------------------------------------- public
void nil_ui_init(void) {
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    build_card();
    build_list();
    build_detail();
    // Battery stays above every page, inside the 30 px rounded-corner mask.
    s_battery = text(s_scr, &lv_font_montserrat_14, COLOR_MUTED, "");
    // x = 240 - 16 keeps the text right of the 192 px avatar and inside the corner arc.
    lv_obj_align(s_battery, LV_ALIGN_TOP_RIGHT, -16, 8);
    lv_obj_add_flag(s_battery, LV_OBJ_FLAG_HIDDEN);

    nil_avatar_init(&s_avatar, s_clips_ok ? s_clips.clips : 1, s_clips_ok ? s_clips.frames : 1,
                    NIL_AVATAR_FRAME_MS, NIL_AVATAR_IDLE_MS, lv_tick_get());
    lv_screen_load(s_scr);
    nil_ui_show_card();
    lv_timer_create(tick_cb, TICK_MS, NULL);
}

static void show_page(nil_page_t p) {
    s_page = p;
    lv_obj_t *pages[] = { s_card, s_list, s_detail };
    for (int i = 0; i < 3; i++) {
        if (i == (int)p) lv_obj_remove_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_detail_toast, LV_OBJ_FLAG_HIDDEN);
    s_toast_until = 0;
    lv_obj_move_foreground(s_battery);
}

void nil_ui_show_card(void) {
    show_page(NIL_PAGE_CARD);
    nil_avatar_rest(&s_avatar, lv_tick_get());
    show_avatar_frame(s_avatar.clip, 0);
}

void nil_ui_avatar_play(void) {
    if (s_page != NIL_PAGE_CARD) return;
    nil_avatar_trigger(&s_avatar, lv_tick_get());
}

void nil_ui_set_recording(bool on) {
    if (on == s_recording) return;
    s_recording = on;
    lv_anim_delete(s_dot, dot_anim);
    if (on) {
        lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_dot);
        lv_anim_set_exec_cb(&a, dot_anim);
        lv_anim_set_values(&a, 256, 210);
        lv_anim_set_duration(&a, 550);
        lv_anim_set_playback_duration(&a, 550);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    } else {
        lv_obj_set_style_transform_scale(s_dot, 256, 0);
        lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    }
}

void nil_ui_show_list(const nil_clip_t *clips, int count, const nil_nav_t *nav) {
    show_page(NIL_PAGE_LIST);
    lv_label_set_text_fmt(s_list_count, "%d", count);
    if (count == 0) lv_obj_remove_flag(s_list_empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_list_empty, LV_OBJ_FLAG_HIDDEN);
    uint16_t top = nil_nav_list_top(nav->index, (uint16_t)count, LIST_ROWS);
    for (int i = 0; i < LIST_ROWS; i++) {
        int idx = top + i;
        if (idx >= count) {
            lv_obj_add_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        bool sel = idx == nav->index;
        lv_obj_remove_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(s_rows[i], lv_color_hex(sel ? COLOR_SELECT : COLOR_BG), 0);
        lv_obj_set_style_border_color(s_rows[i], lv_color_hex(sel ? COLOR_RED : COLOR_BG), 0);
        lv_label_set_text_fmt(s_row_title[i], "录音 %02u", (unsigned)clips[idx].id);
        char buf[16];
        fmt_time(buf, sizeof(buf), clips[idx].data_bytes / NIL_STORE_BYTES_PER_SEC);
        lv_label_set_text(s_row_meta[i], buf);
    }
}

void nil_ui_show_detail(const nil_clip_t *clip, const nil_nav_t *nav) {
    show_page(NIL_PAGE_DETAIL);
    s_clip_bytes = clip->data_bytes;
    lv_label_set_text_fmt(s_clip_title, "录音 %02u", (unsigned)clip->id);
    char buf[16], total[20];
    fmt_time(buf, sizeof(buf), clip->data_bytes / NIL_STORE_BYTES_PER_SEC);
    snprintf(total, sizeof(total), "/ %s", buf);
    lv_label_set_text(s_total, total);
    s_last_pos = UINT32_MAX;
    s_last_playing = -1;
    update_detail_progress();
    nil_ui_update_actions(nav);
}

void nil_ui_update_actions(const nil_nav_t *nav) {
    for (int i = 0; i < NIL_ACTION_COUNT; i++) {
        bool sel = i == nav->action;
        lv_obj_set_style_bg_color(s_actions[i], lv_color_hex(sel ? COLOR_RED_DIM : COLOR_BG), 0);
        lv_obj_set_style_text_color(s_action_labels[i],
                                    lv_color_hex(sel ? 0xFFFFFF : COLOR_ACTION), 0);
    }
}

void nil_ui_toast(nil_toast_t toast) {
    lv_obj_t *label = s_page == NIL_PAGE_CARD ? s_toast : s_detail_toast;
    lv_label_set_text(label, TOAST_TEXT[toast]);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
    s_toast_until = lv_tick_get() + TOAST_MS;
    if (s_toast_until == 0) s_toast_until = 1;
}

void nil_ui_set_battery(int percent) {
    s_battery_pct = percent;
}
