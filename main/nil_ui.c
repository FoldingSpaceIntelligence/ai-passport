// main/nil_ui.c - see nil_ui.h. Layout follows the approved 240x320 prototype (v1).
#include "nil_ui.h"
#include "nil_audio.h"
#include "nil_avatar.h"
#include "nil_avatar_clip.h"
#include "nil_cloud.h"
#include "nil_fonts.h"
#include "nil_meta.h"
#include "nil_net.h"

#include "esp_log.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

// Avatar clips: tools/nil_make_avatar.py -> main/assets/nil_avatar_clips.bin
#define NIL_AVATAR_W        192
#define NIL_AVATAR_H        192
#define NIL_AVATAR_FRAME_MS 125
#define NIL_AVATAR_IDLE_MS  30000
// Frames are decoded at cell resolution (64x64) and LVGL scales them up without
// smoothing, which keeps the pixel-art look and saves 64 KB of RAM for Wi-Fi.
#define NIL_AVATAR_CELLS    64
#define NIL_AVATAR_FRAME_BYTES (NIL_AVATAR_CELLS * NIL_AVATAR_CELLS * 2)

extern const uint8_t nil_avatar_clips_start[] asm("_binary_nil_avatar_clips_bin_start");
extern const uint8_t nil_avatar_clips_end[] asm("_binary_nil_avatar_clips_bin_end");

static const char *TAG = "nil_ui";

// Monochrome neon: every colour is COLOR_NEON at a lower brightness, on black.
// The avatar uses the same steps (tools/nil_make_avatar.py LEVELS).
#define COLOR_BG      0x000000
#define COLOR_NEON    0x39FF14
#define COLOR_MID     0x239E0C
#define COLOR_DIM     0x135407
#define COLOR_SELECT  0x092A03

#define LIST_ROWS   4
#define ROW_H       52
#define HEAD_H      44
#define TICK_MS     40
#define TOAST_MS    2500
#define TEXT_W      208
#define ACTION_Y    132
#define ACTION_STEP 28

static const char *const ACTION_LABELS[NIL_ACTION_COUNT] = {
    "播放", "倒退 15 秒", "快进 15 秒", "纪要", "转写", "删除这条录音",
};

static const char *const TOAST_TEXT[] = {
    [NIL_TOAST_STORAGE_UNAVAILABLE] = "存储不可用",
    [NIL_TOAST_STORAGE_FULL] = "存储空间已满",
    [NIL_TOAST_RECORD_FAILED] = "录音失败",
    [NIL_TOAST_PLAY_FAILED] = "播放失败",
    [NIL_TOAST_DELETE_FAILED] = "删除失败",
    [NIL_TOAST_DELETE_BUSY] = "正在处理这条录音，请稍后再删",
    [NIL_TOAST_BRIGHTNESS_HIGH] = "亮度：高",
    [NIL_TOAST_BRIGHTNESS_MID] = "亮度：中",
    [NIL_TOAST_BRIGHTNESS_LOW] = "亮度：低",
    [NIL_TOAST_NET_FORGOTTEN] = "已清除保存的 Wi-Fi",
    [NIL_TOAST_NET_DONE] = "配网成功，正在返回",
};

static uint8_t s_avatar_buf[NIL_AVATAR_FRAME_BYTES] __attribute__((aligned(4)));
static lv_image_dsc_t s_avatar_dsc;
static nil_clips_t s_clips;
static nil_clip_player_t s_player;
static bool s_clips_ok;
static nil_avatar_t s_avatar;
static uint16_t s_shown_clip, s_shown_frame;

static lv_obj_t *s_scr;
static lv_obj_t *s_card, *s_list, *s_detail, *s_reader, *s_net;
static lv_obj_t *s_avatar_img, *s_dot, *s_clock, *s_toast, *s_page_toast, *s_battery;
static lv_obj_t *s_wifi, *s_wifi_slash;
static lv_obj_t *s_wifi_arc[7];
static lv_obj_t *s_list_empty;
static lv_obj_t *s_rows[LIST_ROWS], *s_row_title[LIST_ROWS], *s_row_meta[LIST_ROWS];
static lv_obj_t *s_clip_title, *s_time, *s_total, *s_bar_fill;
static lv_obj_t *s_actions[NIL_ACTION_COUNT], *s_action_labels[NIL_ACTION_COUNT];
static lv_obj_t *s_reader_title, *s_reader_page, *s_reader_text;
static lv_obj_t *s_net_state, *s_net_ssid, *s_net_ip;

static nil_page_t s_page = NIL_PAGE_CARD;
static bool s_recording;
static uint32_t s_toast_until;
static uint32_t s_clip_bytes;
static uint32_t s_last_pos = UINT32_MAX;
static int s_last_playing = -1;
static volatile int s_battery_pct = -1;
static int s_battery_shown = -2;
static int s_wifi_online = -1;      // 1 online, 0 offline; -1 until first paint
static int64_t s_clock_shown = -2;   // epoch minute on the card clock, -1 for "--:--"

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

static lv_obj_t *header(lv_obj_t *parent, const char *title_text, const char *right,
                        lv_obj_t **right_out) {
    lv_obj_t *title = text(parent, &nil_font_24, COLOR_NEON, title_text);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 16, HEAD_H - 36);
    if (right) {
        lv_obj_t *r = text(parent, &nil_font_12, COLOR_MID, right);
        lv_obj_align(r, LV_ALIGN_TOP_RIGHT, -16, HEAD_H - 26);
        if (right_out) *right_out = r;
    }
    box(parent, 0, HEAD_H, 240, 1, COLOR_DIM);
    return title;
}

// ---------------------------------------------------------------- card
static void dot_anim(void *obj, int32_t v) {
    lv_obj_set_style_transform_scale((lv_obj_t *)obj, v, 0);
}

static void build_card(void) {
    // The avatar background is pure black like the page, so only the head shows.
    s_card = page();
    s_clips_ok = nil_clips_open(&s_clips, nil_avatar_clips_start,
                                (size_t)(nil_avatar_clips_end - nil_avatar_clips_start)) &&
                 s_clips.width == NIL_AVATAR_W && s_clips.height == NIL_AVATAR_H &&
                 s_clips.width / s_clips.scale == NIL_AVATAR_CELLS &&
                 s_clips.height / s_clips.scale == NIL_AVATAR_CELLS;
    if (s_clips_ok) {
        nil_clip_player_init_cells(&s_player, &s_clips, s_avatar_buf);
    } else {
        ESP_LOGE(TAG, "avatar clips invalid");
        memset(s_avatar_buf, 0, sizeof(s_avatar_buf));
    }
    s_avatar_dsc = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565,
            .w = NIL_AVATAR_CELLS,
            .h = NIL_AVATAR_CELLS,
            .stride = NIL_AVATAR_CELLS * 2,
        },
        .data_size = NIL_AVATAR_FRAME_BYTES,
        .data = s_avatar_buf,
    };
    // Flush with the left and top edges of the panel.
    s_avatar_img = lv_image_create(s_card);
    lv_image_set_src(s_avatar_img, &s_avatar_dsc);
    lv_obj_set_pos(s_avatar_img, 0, 0);
    lv_obj_set_size(s_avatar_img, NIL_AVATAR_W, NIL_AVATAR_H);
    lv_image_set_inner_align(s_avatar_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(s_avatar_img, false);

    lv_obj_t *name = text(s_card, &nil_font_36, COLOR_NEON, "Nil");
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 204);
    lv_obj_t *role = text(s_card, &nil_font_16, COLOR_NEON, "清华CS硕士｜空间折叠合伙人");
    lv_obj_align(role, LV_ALIGN_TOP_MID, 0, 250);

    s_toast = text(s_card, &nil_font_12, COLOR_NEON, "");
    lv_obj_align(s_toast, LV_ALIGN_TOP_MID, 0, 276);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);

    s_dot = box(s_card, 114, 320 - 14 - 12, 12, 12, COLOR_NEON);
    lv_obj_set_style_shadow_color(s_dot, lv_color_hex(COLOR_NEON), 0);
    lv_obj_set_style_shadow_spread(s_dot, 3, 0);
    lv_obj_set_style_shadow_opa(s_dot, LV_OPA_30, 0);
    lv_obj_set_style_transform_pivot_x(s_dot, 6, 0);
    lv_obj_set_style_transform_pivot_y(s_dot, 6, 0);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);

    // Shares the dot's slot: the clock shows while idle, the dot while recording.
    s_clock = text(s_card, &nil_font_16, COLOR_MID, "--:--");
    lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 320 - 14 - 12 - 2);
}

// ---------------------------------------------------------------- list
static void build_list(void) {
    s_list = page();
    header(s_list, "录音", NULL, NULL);
    for (int i = 0; i < LIST_ROWS; i++) {
        lv_obj_t *row = box(s_list, 0, HEAD_H + 7 + i * ROW_H, 240, ROW_H, COLOR_BG);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(row, 3, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(COLOR_BG), 0);
        s_row_title[i] = text(row, &nil_font_24, COLOR_NEON, "");
        lv_obj_set_pos(s_row_title[i], 16, 6);
        lv_obj_set_width(s_row_title[i], TEXT_W);
        lv_label_set_long_mode(s_row_title[i], LV_LABEL_LONG_DOT);
        s_row_meta[i] = text(row, &nil_font_12, COLOR_MID, "");
        lv_obj_set_pos(s_row_meta[i], 16, 34);
        lv_obj_set_width(s_row_meta[i], TEXT_W);
        lv_label_set_long_mode(s_row_meta[i], LV_LABEL_LONG_CLIP);
        s_rows[i] = row;
    }
    s_list_empty = text(s_list, &nil_font_12, COLOR_MID, "还没有录音\n在工牌页按确定开始录音");
    lv_obj_set_style_text_align(s_list_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(s_list_empty, 6, 0);
    lv_obj_align(s_list_empty, LV_ALIGN_TOP_MID, 0, 120);
}

// ---------------------------------------------------------------- detail
static void build_detail(void) {
    s_detail = page();
    header(s_detail, "录音", "长按确定返回", NULL);
    s_clip_title = text(s_detail, &nil_font_24, COLOR_NEON, "");
    lv_obj_set_pos(s_clip_title, 16, 54);
    lv_obj_set_width(s_clip_title, TEXT_W);
    lv_label_set_long_mode(s_clip_title, LV_LABEL_LONG_DOT);
    s_time = text(s_detail, &nil_font_24, COLOR_NEON, "0:00");
    lv_obj_set_pos(s_time, 16, 84);
    s_total = text(s_detail, &nil_font_12, COLOR_MID, "/ 0:00");
    lv_obj_align_to(s_total, s_time, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -2);

    lv_obj_t *track = box(s_detail, 16, 120, 208, 4, COLOR_DIM);
    s_bar_fill = box(track, 0, 0, 0, 4, COLOR_NEON);

    for (int i = 0; i < NIL_ACTION_COUNT; i++) {
        lv_obj_t *a = box(s_detail, 16, ACTION_Y + i * ACTION_STEP, 208, ACTION_STEP - 2, COLOR_BG);
        lv_obj_set_style_border_width(a, 1, 0);
        lv_obj_set_style_border_color(a, lv_color_hex(COLOR_BG), 0);
        s_action_labels[i] = text(a, &nil_font_12, COLOR_MID, ACTION_LABELS[i]);
        lv_obj_align(s_action_labels[i], LV_ALIGN_LEFT_MID, 10, 0);
        s_actions[i] = a;
    }
}

// ---------------------------------------------------------------- reader
static void build_reader(void) {
    s_reader = page();
    s_reader_title = header(s_reader, "纪要", "", &s_reader_page);
    s_reader_text = text(s_reader, &nil_font_16, COLOR_NEON, "");
    lv_obj_set_pos(s_reader_text, 16, HEAD_H + 10);
    // Lines are broken by nil_text_page(); the wider label never wraps them again.
    lv_obj_set_width(s_reader_text, 224);
    lv_label_set_long_mode(s_reader_text, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_line_space(s_reader_text, 4, 0);
}

// ---------------------------------------------------------------- Wi-Fi setup
static void build_net(void) {
    s_net = page();
    header(s_net, "联网", "长按确定返回", NULL);
    s_net_state = text(s_net, &nil_font_16, COLOR_NEON, "");
    lv_obj_set_pos(s_net_state, 16, 58);
    s_net_ssid = text(s_net, &nil_font_16, COLOR_MID, "");
    lv_obj_set_pos(s_net_ssid, 16, 84);
    lv_obj_set_width(s_net_ssid, TEXT_W);
    lv_label_set_long_mode(s_net_ssid, LV_LABEL_LONG_DOT);
    s_net_ip = text(s_net, &nil_font_12, COLOR_MID, "");
    lv_obj_set_pos(s_net_ip, 16, 108);
    box(s_net, 16, 132, 208, 1, COLOR_DIM);
    lv_obj_t *steps = text(s_net, &nil_font_12, COLOR_NEON,
                           "1. 微信搜索小程序\n"
                           "   蓝牙配网-FoloToy AI PASSPORT\n"
                           "2. 选择设备 " NIL_NET_DEVICE_NAME "\n"
                           "3. 填写 2.4G Wi-Fi 名称和密码");
    lv_obj_set_style_text_line_space(steps, 6, 0);
    lv_obj_set_pos(steps, 16, 146);
    lv_obj_t *hint = text(s_net, &nil_font_12, COLOR_MID, "长按下键：清除已保存的 Wi-Fi");
    lv_obj_set_pos(hint, 16, 250);
}

// 14x12 pixel Wi-Fi mark. Bright arcs mean online; dim arcs plus a slash mean offline.
static lv_obj_t *wifi_plate(lv_obj_t *parent) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, 14, 12);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void build_wifi(void) {
    static const int arc[7][4] = {
        {2, 0, 10, 1}, {0, 1, 2, 2}, {12, 1, 2, 2},
        {4, 4, 6, 1}, {2, 5, 2, 2}, {10, 5, 2, 2},
        {6, 9, 2, 2},
    };
    static const int slash[6][2] = {{11, 0}, {9, 2}, {7, 4}, {5, 6}, {3, 8}, {1, 10}};
    s_wifi = wifi_plate(s_scr);
    for (int i = 0; i < 7; i++) {
        s_wifi_arc[i] = box(s_wifi, arc[i][0], arc[i][1], arc[i][2], arc[i][3], COLOR_DIM);
    }
    s_wifi_slash = wifi_plate(s_wifi);
    for (int i = 0; i < 6; i++) box(s_wifi_slash, slash[i][0], slash[i][1], 2, 2, COLOR_NEON);
    lv_obj_add_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);
}

static void paint_wifi(bool online) {
    int on = online ? 1 : 0;
    if (on == s_wifi_online) return;
    s_wifi_online = on;
    uint32_t color = online ? COLOR_NEON : COLOR_DIM;
    for (int i = 0; i < 7; i++) {
        lv_obj_set_style_bg_color(s_wifi_arc[i], lv_color_hex(color), 0);
    }
    if (online) lv_obj_add_flag(s_wifi_slash, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(s_wifi_slash, LV_OBJ_FLAG_HIDDEN);
}

static void update_net_badge(const nil_net_status_t *st) {
    paint_wifi(st->online);
}

// Battery stays off the card. The Wi-Fi icon sits left of it, and only on the list.
static void place_status(void) {
    bool batt = s_page != NIL_PAGE_CARD && s_battery_pct >= 0;
    if (batt) lv_obj_remove_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
    if (s_page == NIL_PAGE_LIST) {
        lv_obj_remove_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);
        if (batt) {
            lv_obj_update_layout(s_battery);
            lv_obj_align_to(s_wifi, s_battery, LV_ALIGN_OUT_LEFT_MID, -4, 0);
        } else {
            lv_obj_align(s_wifi, LV_ALIGN_TOP_RIGHT, -16, 8);
        }
        lv_obj_move_foreground(s_wifi);
    } else {
        lv_obj_add_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_move_foreground(s_battery);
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

static void update_clock(void) {
    uint32_t epoch = nil_store_now();
    int64_t minute = epoch ? (int64_t)(epoch / 60) : -1;
    if (minute == s_clock_shown) return;
    struct tm tm;
    time_t when = (time_t)epoch;
    if (epoch && localtime_r(&when, &tm)) {
        lv_label_set_text_fmt(s_clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
    } else {
        lv_label_set_text(s_clock, "--:--");
    }
    s_clock_shown = minute;
}

static void tick_cb(lv_timer_t *t) {
    (void)t;
    uint32_t now = lv_tick_get();
    if (s_page == NIL_PAGE_CARD) {
        uint16_t frame = nil_avatar_update(&s_avatar, now);
        show_avatar_frame(s_avatar.clip, frame);
        if (!s_recording) update_clock();
    } else if (s_page == NIL_PAGE_DETAIL) {
        update_detail_progress();
    }
    if (s_toast_until && (int32_t)(now - s_toast_until) >= 0) {
        lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_page_toast, LV_OBJ_FLAG_HIDDEN);
        s_toast_until = 0;
    }
    int pct = s_battery_pct;
    if (pct != s_battery_shown) {
        if (pct >= 0) lv_label_set_text_fmt(s_battery, "%d%%", pct);
        s_battery_shown = pct;
        place_status();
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
    build_reader();
    build_net();
    // Toast for every page but the card, which has its own above the recording dot.
    s_page_toast = text(s_scr, &nil_font_12, COLOR_NEON, "");
    lv_obj_align(s_page_toast, LV_ALIGN_TOP_MID, 0, 300);
    lv_obj_add_flag(s_page_toast, LV_OBJ_FLAG_HIDDEN);
    // Battery is hidden on the card. Elsewhere it sits inside the 30 px corner mask.
    s_battery = text(s_scr, &nil_font_12, COLOR_MID, "");
    lv_obj_align(s_battery, LV_ALIGN_TOP_RIGHT, -16, 8);
    lv_obj_add_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
    build_wifi();

    nil_avatar_init(&s_avatar, s_clips_ok ? s_clips.clips : 1, s_clips_ok ? s_clips.frames : 1,
                    NIL_AVATAR_FRAME_MS, NIL_AVATAR_IDLE_MS, lv_tick_get());
    lv_screen_load(s_scr);
    nil_ui_show_card();
    lv_timer_create(tick_cb, TICK_MS, NULL);
}

static void show_page(nil_page_t p) {
    s_page = p;
    lv_obj_t *pages[] = { s_card, s_list, s_detail, s_reader, s_net };
    for (int i = 0; i < (int)(sizeof(pages) / sizeof(pages[0])); i++) {
        if (i == (int)p) lv_obj_remove_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_toast, LV_OBJ_FLAG_HIDDEN);
    s_toast_until = 0;
    lv_obj_move_foreground(s_page_toast);
    place_status();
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
        lv_obj_add_flag(s_clock, LV_OBJ_FLAG_HIDDEN);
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
        update_clock();
        lv_obj_remove_flag(s_clock, LV_OBJ_FLAG_HIDDEN);
    }
}

static void set_clip_title(lv_obj_t *label, const nil_clip_t *clip) {
    if (clip->title[0]) lv_label_set_text(label, clip->title);
    else lv_label_set_text_fmt(label, "录音 %02u", (unsigned)clip->id);
}

static void row_meta(const nil_clip_t *clip, const nil_net_status_t *st, uint16_t active,
                     uint8_t stage, char *buf, size_t len) {
    struct tm tm;
    time_t when = (time_t)clip->epoch;
    bool dated = clip->epoch && localtime_r(&when, &tm);
    nil_meta_format_row(buf, len, dated ? &tm : NULL, clip->data_bytes / NIL_STORE_BYTES_PER_SEC);
    const char *status = nil_meta_status(clip->state, clip->id == active, stage,
                                         nil_cloud_blocked(), st->configured, st->online);
    if (status) {
        size_t used = strlen(buf);
        snprintf(buf + used, len - used, "  %s", status);
    }
}

void nil_ui_show_list(const nil_clip_t *clips, int count, const nil_nav_t *nav) {
    nil_net_status_t st;
    nil_net_status(&st);
    uint16_t active;
    uint8_t stage;
    nil_cloud_activity(&active, &stage);
    show_page(NIL_PAGE_LIST);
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
        lv_obj_set_style_border_color(s_rows[i], lv_color_hex(sel ? COLOR_NEON : COLOR_BG), 0);
        set_clip_title(s_row_title[i], &clips[idx]);
        char buf[64];
        row_meta(&clips[idx], &st, active, stage, buf, sizeof(buf));
        lv_label_set_text(s_row_meta[i], buf);
    }
}

void nil_ui_show_detail(const nil_clip_t *clip, const nil_nav_t *nav) {
    show_page(NIL_PAGE_DETAIL);
    s_clip_bytes = clip->data_bytes;
    set_clip_title(s_clip_title, clip);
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
        lv_obj_set_style_bg_color(s_actions[i], lv_color_hex(sel ? COLOR_SELECT : COLOR_BG), 0);
        lv_obj_set_style_border_color(s_actions[i], lv_color_hex(sel ? COLOR_NEON : COLOR_BG), 0);
        lv_obj_set_style_text_color(s_action_labels[i],
                                    lv_color_hex(sel ? COLOR_NEON : COLOR_MID), 0);
    }
}

void nil_ui_set_detail_title(const nil_clip_t *clip) {
    set_clip_title(s_clip_title, clip);
}

void nil_ui_show_reader(const char *title, const char *text_str, int page_no, int pages) {
    show_page(NIL_PAGE_READER);
    lv_label_set_text(s_reader_title, title);
    lv_label_set_text(s_reader_text, text_str);
    lv_obj_set_style_text_color(s_reader_text, lv_color_hex(pages ? COLOR_NEON : COLOR_MID), 0);
    if (pages) lv_label_set_text_fmt(s_reader_page, "%d/%d", page_no + 1, pages);
    else lv_label_set_text(s_reader_page, "");
}

int nil_ui_reader_width(void *ctx, uint32_t cp) {
    (void)ctx;
    return (int)lv_font_get_glyph_width(&nil_font_16, cp, 0);
}

void nil_ui_show_net(void) {
    show_page(NIL_PAGE_NET);
    nil_ui_update_net();
}

void nil_ui_update_net(void) {
    nil_net_status_t st;
    nil_net_status(&st);
    update_net_badge(&st);
    if (s_page != NIL_PAGE_NET) return;
    const char *state;
    if (st.provision_failed) state = "蓝牙启动失败";
    else if (!st.provisioning) state = "正在启动蓝牙配网…";
    else if (st.online) state = "已联网";
    else if (st.phone_failed) state = "连接失败，请检查密码后重试";
    else if (st.phone) state = st.configured ? "手机已连接，正在联网" : "手机已连接";
    else if (st.configured) state = "正在连接 Wi-Fi";
    else state = "等待手机连接";
    lv_label_set_text(s_net_state, state);
    if (st.configured) lv_label_set_text_fmt(s_net_ssid, "Wi-Fi：%s", st.ssid);
    else lv_label_set_text(s_net_ssid, "还没有保存 Wi-Fi");
    if (st.online) lv_label_set_text_fmt(s_net_ip, "IP %s", st.ip);
    else lv_label_set_text(s_net_ip, "");
}

void nil_ui_toast(nil_toast_t toast) {
    lv_obj_t *label = s_page == NIL_PAGE_CARD ? s_toast : s_page_toast;
    lv_label_set_text(label, TOAST_TEXT[toast]);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
    s_toast_until = lv_tick_get() + TOAST_MS;
    if (s_toast_until == 0) s_toast_until = 1;
}

void nil_ui_set_battery(int percent) {
    s_battery_pct = percent;
}
