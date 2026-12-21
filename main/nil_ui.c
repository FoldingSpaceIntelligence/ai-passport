// main/nil_ui.c - see nil_ui.h. Layout follows the approved 240x320 prototype (v1).
#include "nil_ui.h"
#include "nil_audio.h"
#include "nil_avatar.h"
#include "nil_avatar_clip.h"
#include "nil_cloud.h"
#include "nil_fonts.h"
#include "nil_inbox.h"
#include "nil_meta.h"
#include "nil_net.h"
#include "nil_text.h"

#include "esp_log.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "nil_member.h"

// Avatar clips: tools/nil_make_avatar.py -> main/assets/nil_avatar_clips.bin
#define NIL_AVATAR_W        192
#define NIL_AVATAR_H        192
#define NIL_AVATAR_FRAME_MS 125
// Frames are decoded at cell resolution (64x64) and LVGL scales them up without
// smoothing, which keeps the pixel-art look and saves 64 KB of RAM for Wi-Fi.
#define NIL_AVATAR_CELLS    64
#define NIL_AVATAR_FRAME_BYTES (NIL_AVATAR_CELLS * NIL_AVATAR_CELLS * 2)

extern const uint8_t nil_avatar_clips_start[] asm("_binary_nil_avatar_clips_bin_start");
extern const uint8_t nil_avatar_clips_end[] asm("_binary_nil_avatar_clips_bin_end");

static const char *TAG = "nil_ui";

// The 36 px face deliberately contains only the glyphs used by the checked-in
// team names (plus UI strings). A profile edited in DSH may contain any GB2312
// name, so fall back to the 24 px face that carries the full common set. The
// plugin validates the profile; this check also protects older or manually
// applied profiles from asking LVGL for a missing glyph.
static bool font_covers_text(const lv_font_t *font, const char *text) {
    if (!text || !*text) return false;
    size_t remaining = strlen(text);
    while (remaining) {
        uint32_t cp;
        size_t used = nil_utf8_decode(text, remaining, &cp);
        if (!used || cp == 0xFFFD) return false;
        lv_font_glyph_dsc_t glyph = {0};
        if (!lv_font_get_glyph_dsc(font, &glyph, cp, 0) || glyph.is_placeholder) return false;
        text += used;
        remaining -= used;
    }
    return true;
}

// Monochrome neon: every colour is COLOR_NEON at a lower brightness, on black.
// The avatar uses the same steps (tools/nil_make_avatar.py LEVELS).
#define COLOR_BG      0x000000
#define COLOR_NEON    0x39FF14
#define COLOR_MID     0x239E0C
#define COLOR_DIM     0x135407
#define COLOR_SELECT  0x092A03
#define COLOR_RECORD  0x39FF14

#define LIST_ROWS   4
#define ROW_H       52
#define HEAD_H      44
#define PLAYBACK_MS 100
#define TOAST_MS    2500
#define TEXT_W      208
#define ACTION_Y    132
#define ACTION_STEP 26
#define TODO_ROW_H  55
#define INBOX_ROW_H 51

static const char *const ACTION_LABELS[NIL_ACTION_COUNT] = {
    "播放", "倒退 15 秒", "快进 15 秒", "纪要", "转写", "删除这条录音",
};

static const char RECORDING_TEXT[] = "正在录音...";

static const char *const TOAST_TEXT[] = {
    [NIL_TOAST_STORAGE_UNAVAILABLE] = "存储不可用",
    [NIL_TOAST_STORAGE_FULL] = "存储空间已满",
    [NIL_TOAST_RECORD_FAILED] = "录音失败",
    [NIL_TOAST_RECORDING] = RECORDING_TEXT,
    [NIL_TOAST_PLAY_FAILED] = "播放失败",
    [NIL_TOAST_DELETE_FAILED] = "删除失败",
    [NIL_TOAST_DELETE_BUSY] = "正在处理这条录音，请稍后再删",
    [NIL_TOAST_BRIGHTNESS_HIGH] = "亮度：高",
    [NIL_TOAST_BRIGHTNESS_MID] = "亮度：中",
    [NIL_TOAST_BRIGHTNESS_LOW] = "亮度：低",
    [NIL_TOAST_NET_FORGOTTEN] = "已清除保存的 Wi-Fi",
    [NIL_TOAST_NET_DONE] = "配网成功，正在返回",
    [NIL_TOAST_TODO_SAVE_FAILED] = "保存失败",
    [NIL_TOAST_NO_LOCAL_AUDIO] = "本机无音频",
    [NIL_TOAST_INBOX_ACK_SENT] = "正在确认收到…",
    [NIL_TOAST_INBOX_ALREADY] = "这条通知已确认",
    [NIL_TOAST_INBOX_BUSY] = "正在确认上一条",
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
static lv_obj_t *s_avatar_img, *s_dot, *s_toast, *s_page_toast, *s_battery;
static lv_obj_t *s_card_inbox;
static lv_obj_t *s_wifi, *s_wifi_slash;
static lv_obj_t *s_wifi_arc[7];
static lv_obj_t *s_list_empty;
static lv_obj_t *s_rows[LIST_ROWS], *s_row_title[LIST_ROWS], *s_row_meta[LIST_ROWS];
static lv_obj_t *s_clip_title, *s_time, *s_total, *s_bar_fill;
static lv_obj_t *s_actions[NIL_ACTION_COUNT], *s_action_labels[NIL_ACTION_COUNT];
static lv_obj_t *s_reader_title, *s_reader_page, *s_reader_text;
static lv_obj_t *s_net_state, *s_net_ssid, *s_net_ip;
static lv_obj_t *s_todo, *s_todo_empty, *s_todo_position;
static lv_obj_t *s_todo_rows[NIL_TODO_ROWS], *s_todo_labels[NIL_TODO_ROWS];
static lv_obj_t *s_todo_checks[NIL_TODO_ROWS];
static lv_obj_t *s_inbox, *s_inbox_detail, *s_inbox_empty, *s_inbox_position;
static lv_obj_t *s_inbox_rows[LIST_ROWS], *s_inbox_title[LIST_ROWS], *s_inbox_meta[LIST_ROWS];
static lv_obj_t *s_notice_kind, *s_notice_title, *s_notice_body, *s_notice_time, *s_notice_action;

static nil_page_t s_page = NIL_PAGE_CARD;
static bool s_recording;
static lv_timer_t *s_avatar_timer, *s_playback_timer, *s_toast_timer;
static uint32_t s_clip_bytes;
static uint32_t s_last_pos = UINT32_MAX;
static int s_last_playing = -1;
static int s_battery_pct = -1;
static int s_wifi_online = -1;      // 1 online, 0 offline; -1 until first paint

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

    const lv_font_t *name_font = font_covers_text(&nil_font_36, NIL_MEMBER_NAME)
                              ? &nil_font_36 : &nil_font_24;
    const int name_y = name_font == &nil_font_36 ? 204 : 212;
    for (int offset_y = 0; offset_y <= 1; offset_y++) {
        for (int offset_x = -1; offset_x <= 1; offset_x++) {
            lv_obj_t *name = text(s_card, name_font, COLOR_NEON, NIL_MEMBER_NAME);
            lv_obj_align(name, LV_ALIGN_TOP_MID, offset_x, name_y + offset_y);
        }
    }

    lv_obj_t *role = text(s_card, &nil_font_14, COLOR_NEON, NIL_MEMBER_TITLE);
    lv_obj_align(role, LV_ALIGN_TOP_MID, 0, 251);

    s_toast = text(s_card, &nil_font_12, COLOR_NEON, "");
    lv_obj_align(s_toast, LV_ALIGN_TOP_MID, 0, 276);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);

    s_card_inbox = text(s_card, &nil_font_12, COLOR_MID, "长按下：Agent 收件箱");
    lv_obj_align(s_card_inbox, LV_ALIGN_BOTTOM_MID, 0, -3);

    s_dot = box(s_card, 114, 320 - 14 - 12, 12, 12, COLOR_RECORD);
    lv_obj_set_style_shadow_color(s_dot, lv_color_hex(COLOR_RECORD), 0);
    lv_obj_set_style_shadow_spread(s_dot, 3, 0);
    lv_obj_set_style_shadow_opa(s_dot, LV_OPA_30, 0);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- list
static void build_list(void) {
    const int row_width = 240;
    const int text_left = 16;
    s_list = page();
    header(s_list, "录音", NULL, NULL);
    for (int i = 0; i < LIST_ROWS; i++) {
        lv_obj_t *row = box(s_list, 0, HEAD_H + 7 + i * ROW_H, row_width, ROW_H, COLOR_BG);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(row, 3, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(COLOR_BG), 0);
        s_row_title[i] = text(row, &nil_font_24, COLOR_NEON, "");
        lv_obj_set_pos(s_row_title[i], text_left, 6);
        lv_obj_set_width(s_row_title[i], TEXT_W);
        lv_label_set_long_mode(s_row_title[i], LV_LABEL_LONG_DOT);
        s_row_meta[i] = text(row, &nil_font_12, COLOR_MID, "");
        lv_obj_set_pos(s_row_meta[i], text_left, 34);
        // A full date, duration and status can exceed the title's width.
        lv_obj_set_width(s_row_meta[i], row_width - text_left);
        lv_label_set_long_mode(s_row_meta[i], LV_LABEL_LONG_CLIP);
        s_rows[i] = row;
    }
    s_list_empty = text(s_list, &nil_font_12, COLOR_MID, "还没有录音\n在工牌页按确定开始录音");
    lv_obj_set_style_text_align(s_list_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(s_list_empty, 6, 0);
    lv_obj_align(s_list_empty, LV_ALIGN_TOP_MID, 0, 120);
    lv_obj_t *hint = text(s_list, &nil_font_12, COLOR_MID, "上下选择 短按确定打开 长按确定待办\n长按下键配网");
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -4);
}

// Create the rows only while on the todo page to free RAM for recording and Wi-Fi.
static void build_todos(void) {
    s_todo = page();
    header(s_todo, "待办", NULL, NULL);
    s_todo_position = text(s_todo, &nil_font_12, COLOR_MID, "");
    lv_obj_align(s_todo_position, LV_ALIGN_TOP_RIGHT, -16, 25);

    static const lv_point_precise_t check[] = { { 3, 7 }, { 6, 10 }, { 12, 4 } };
    for (int i = 0; i < NIL_TODO_ROWS; i++) {
        lv_obj_t *row = box(s_todo, 0, HEAD_H + 6 + i * TODO_ROW_H, 240, TODO_ROW_H, COLOR_BG);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(row, 3, 0);
        lv_obj_t *square = box(row, 16, 8, 16, 16, COLOR_BG);
        lv_obj_set_style_border_width(square, 1, 0);
        lv_obj_set_style_border_color(square, lv_color_hex(COLOR_NEON), 0);
        lv_obj_t *mark = lv_line_create(square);
        lv_obj_set_pos(mark, -1, -1);
        lv_line_set_points(mark, check, sizeof(check) / sizeof(check[0]));
        lv_obj_set_style_line_color(mark, lv_color_hex(COLOR_NEON), 0);
        lv_obj_set_style_line_width(mark, 2, 0);
        s_todo_checks[i] = mark;
        lv_obj_t *label = text(row, &nil_font_16, COLOR_NEON, "");
        lv_obj_set_pos(label, 44, 3);
        lv_obj_set_size(label, 180, TODO_ROW_H - 5);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        s_todo_labels[i] = label;
        s_todo_rows[i] = row;
    }
    s_todo_empty = text(s_todo, &nil_font_16, COLOR_MID, "");
    lv_obj_set_style_text_align(s_todo_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_todo_empty, LV_ALIGN_TOP_MID, 0, 120);
    lv_obj_t *hint = text(s_todo, &nil_font_12, COLOR_MID, "短按确定键勾选 长按切换页面");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
}

// ---------------------------------------------------------------- Agent inbox
static const char *inbox_kind_text(const nil_inbox_item_t *item) {
    if (!item) return "通知";
    if (item->kind == NIL_INBOX_KIND_APPROVAL) return "审批";
    if (item->kind == NIL_INBOX_KIND_TODO) return "待办";
    return "通知";
}

// Rows live only while an inbox page is open, leaving their RAM for Wi-Fi and
// the TLS request. The inbox itself stays in the small cloud-side snapshot.
static void build_inbox(void) {
    s_inbox = page();
    header(s_inbox, "Agent 收件箱", "", &s_inbox_position);
    for (int i = 0; i < LIST_ROWS; i++) {
        lv_obj_t *row = box(s_inbox, 0, HEAD_H + 7 + i * INBOX_ROW_H, 240, INBOX_ROW_H, COLOR_BG);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(row, 3, 0);
        s_inbox_title[i] = text(row, &nil_font_16, COLOR_NEON, "");
        lv_obj_set_pos(s_inbox_title[i], 16, 3);
        lv_obj_set_size(s_inbox_title[i], 208, 24);
        lv_label_set_long_mode(s_inbox_title[i], LV_LABEL_LONG_DOT);
        s_inbox_meta[i] = text(row, &nil_font_12, COLOR_MID, "");
        lv_obj_set_pos(s_inbox_meta[i], 16, 29);
        s_inbox_rows[i] = row;
    }
    s_inbox_empty = text(s_inbox, &nil_font_16, COLOR_MID, "");
    lv_obj_set_style_text_align(s_inbox_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_inbox_empty, 208);
    lv_label_set_long_mode(s_inbox_empty, LV_LABEL_LONG_WRAP);
    lv_obj_align(s_inbox_empty, LV_ALIGN_TOP_MID, 0, 118);
    lv_obj_t *hint = text(s_inbox, &nil_font_12, COLOR_MID, "上下选择 短按确定打开 长按确定回首页");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
}

static void build_inbox_detail(void) {
    s_inbox_detail = page();
    header(s_inbox_detail, "Agent 通知", NULL, NULL);
    s_notice_kind = text(s_inbox_detail, &nil_font_12, COLOR_MID, "");
    lv_obj_set_pos(s_notice_kind, 16, 50);
    s_notice_title = text(s_inbox_detail, &nil_font_24, COLOR_NEON, "");
    lv_obj_set_pos(s_notice_title, 16, 71);
    lv_obj_set_size(s_notice_title, 208, 56);
    lv_label_set_long_mode(s_notice_title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_line_space(s_notice_title, 2, 0);
    s_notice_time = text(s_inbox_detail, &nil_font_12, COLOR_MID, "");
    lv_obj_set_pos(s_notice_time, 16, 130);
    box(s_inbox_detail, 16, 150, 208, 1, COLOR_DIM);
    s_notice_body = text(s_inbox_detail, &nil_font_16, COLOR_NEON, "");
    lv_obj_set_pos(s_notice_body, 16, 158);
    lv_obj_set_size(s_notice_body, 208, 118);
    lv_label_set_long_mode(s_notice_body, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_line_space(s_notice_body, 3, 0);
    s_notice_action = text(s_inbox_detail, &nil_font_12, COLOR_MID, "");
    lv_obj_align(s_notice_action, LV_ALIGN_BOTTOM_MID, 0, -8);
}

// ---------------------------------------------------------------- detail
static void build_detail(void) {
    s_detail = page();
    header(s_detail, "录音", NULL, NULL);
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
    lv_obj_t *hint = text(s_detail, &nil_font_12, COLOR_MID, "上下选择 短按确定执行 长按确定返回");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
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
    lv_obj_t *hint = text(s_reader, &nil_font_12, COLOR_MID, "上下翻页 短按确定下一页 长按确定返回");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
}

// ---------------------------------------------------------------- Wi-Fi setup
static void build_net(void) {
    s_net = page();
    header(s_net, "联网", NULL, NULL);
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
    lv_obj_t *hint = text(s_net, &nil_font_12, COLOR_MID, "长按下键清除Wi-Fi 长按确定返回");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);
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
    if (batt) {
        lv_label_set_text_fmt(s_battery, "%d%%", s_battery_pct);
        lv_obj_remove_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_battery, LV_OBJ_FLAG_HIDDEN);
    }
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
    bool playing = s_clip_bytes && nil_audio_is_playing();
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

static void avatar_tick(lv_timer_t *timer) {
    uint16_t frame = nil_avatar_update(&s_avatar, lv_tick_get());
    show_avatar_frame(s_avatar.clip, frame);
    if (!s_avatar.playing) lv_timer_pause(timer);
}

static void hide_toast(lv_timer_t *timer) {
    if (timer) lv_timer_pause(timer);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_toast, LV_OBJ_FLAG_HIDDEN);
}

static void playback_tick(lv_timer_t *timer) {
    update_detail_progress();
    if (timer && !nil_audio_is_playing()) lv_timer_pause(timer);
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
                    NIL_AVATAR_FRAME_MS);
    s_avatar_timer = lv_timer_create(avatar_tick, NIL_AVATAR_FRAME_MS, NULL);
    s_playback_timer = lv_timer_create(playback_tick, PLAYBACK_MS, NULL);
    s_toast_timer = lv_timer_create(hide_toast, TOAST_MS, NULL);
    lv_screen_load(s_scr);
    nil_ui_show_card();
}

static void show_page(nil_page_t p) {
    if (p != NIL_PAGE_TODO && s_todo) {
        lv_obj_delete(s_todo);
        s_todo = NULL;
    }
    if (p != NIL_PAGE_INBOX && p != NIL_PAGE_INBOX_DETAIL) {
        if (s_inbox) { lv_obj_delete(s_inbox); s_inbox = NULL; }
        if (s_inbox_detail) { lv_obj_delete(s_inbox_detail); s_inbox_detail = NULL; }
    }
    s_page = p;
    lv_obj_t *pages[] = { s_card, s_list, s_detail, s_reader, s_net, s_todo, s_inbox, s_inbox_detail };
    for (int i = 0; i < (int)(sizeof(pages) / sizeof(pages[0])); i++) {
        if (!pages[i]) continue;
        if (i == (int)p) lv_obj_remove_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_avatar_timer) lv_timer_pause(s_avatar_timer);
    if (s_playback_timer) lv_timer_pause(s_playback_timer);
    hide_toast(s_toast_timer);
    lv_obj_move_foreground(s_page_toast);
    place_status();
}

void nil_ui_show_todos(const nil_todo_page_t *page, uint16_t selected, bool time_known) {
    if (!s_todo) build_todos();
    if (s_page != NIL_PAGE_TODO) show_page(NIL_PAGE_TODO);
    if (page->count) {
        lv_obj_add_flag(s_todo_empty, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(s_todo_position, "%u/%u", (unsigned)selected + 1, (unsigned)page->count);
    } else {
        lv_label_set_text(s_todo_position, "");
        lv_label_set_text(s_todo_empty, time_known ? "近三天没有待办" : "联网对时后显示待办");
        lv_obj_remove_flag(s_todo_empty, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < NIL_TODO_ROWS; i++) {
        int index = page->first + i;
        const nil_todo_t *item = &page->rows[i];
        if (index >= page->count || !item->clip_id) {
            lv_obj_add_flag(s_todo_rows[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_todo_rows[i], LV_OBJ_FLAG_HIDDEN);
        bool active = index == selected;
        lv_obj_set_style_bg_color(s_todo_rows[i], lv_color_hex(active ? COLOR_SELECT : COLOR_BG), 0);
        lv_obj_set_style_border_color(s_todo_rows[i], lv_color_hex(active ? COLOR_NEON : COLOR_BG), 0);
        if (item->checked) lv_obj_remove_flag(s_todo_checks[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s_todo_checks[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_color(s_todo_labels[i], lv_color_hex(item->checked ? COLOR_MID : COLOR_NEON), 0);
        lv_label_set_text(s_todo_labels[i], item->text);
    }
}

void nil_ui_show_inbox(const nil_inbox_t *inbox, const nil_nav_t *nav, bool configured) {
    if (!s_inbox) build_inbox();
    if (s_page != NIL_PAGE_INBOX) show_page(NIL_PAGE_INBOX);
    uint16_t count = inbox ? inbox->count : 0;
    uint16_t selected = nav && nav->inbox_index < count ? nav->inbox_index : 0;
    if (count) {
        lv_obj_add_flag(s_inbox_empty, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(s_inbox_position, "%u/%u", (unsigned)selected + 1, (unsigned)count);
    } else {
        lv_label_set_text(s_inbox_position, "");
        lv_label_set_text(s_inbox_empty,
                          configured ? "暂无 Agent 通知\n联网后会自动拉取" :
                                       "未配置 Agent 收件箱\n请在插件绑定后重新生成固件");
        lv_obj_remove_flag(s_inbox_empty, LV_OBJ_FLAG_HIDDEN);
    }
    uint16_t top = nil_nav_list_top(selected, count, LIST_ROWS);
    for (int i = 0; i < LIST_ROWS; i++) {
        uint16_t index = top + (uint16_t)i;
        const nil_inbox_item_t *item = nil_inbox_at(inbox, index);
        if (!item) {
            lv_obj_add_flag(s_inbox_rows[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_inbox_rows[i], LV_OBJ_FLAG_HIDDEN);
        bool active = index == selected;
        lv_obj_set_style_bg_color(s_inbox_rows[i], lv_color_hex(active ? COLOR_SELECT : COLOR_BG), 0);
        lv_obj_set_style_border_color(s_inbox_rows[i], lv_color_hex(active ? COLOR_NEON : COLOR_BG), 0);
        lv_obj_set_style_text_color(s_inbox_title[i], lv_color_hex(item->acked ? COLOR_MID : COLOR_NEON), 0);
        lv_label_set_text(s_inbox_title[i], item->title[0] ? item->title : "(无标题)");
        char meta[64];
        snprintf(meta, sizeof(meta), "%s · %s", inbox_kind_text(item), item->acked ? "已确认" : "未读");
        lv_label_set_text(s_inbox_meta[i], meta);
    }
}

void nil_ui_show_inbox_detail(const nil_inbox_item_t *item, const nil_nav_t *nav) {
    (void)nav;
    if (!item) return;
    if (!s_inbox_detail) build_inbox_detail();
    if (s_page != NIL_PAGE_INBOX_DETAIL) show_page(NIL_PAGE_INBOX_DETAIL);
    lv_label_set_text_fmt(s_notice_kind, "%s · %s", inbox_kind_text(item), item->acked ? "已确认" : "未读");
    lv_label_set_text(s_notice_title, item->title[0] ? item->title : "(无标题)");
    if (item->created_at[0]) lv_label_set_text_fmt(s_notice_time, "时间：%s", item->created_at);
    else lv_label_set_text(s_notice_time, "");
    lv_label_set_text(s_notice_body, item->body[0] ? item->body : "(无正文)");
    lv_label_set_text(s_notice_action,
                      item->acked ? "已确认收到 · 长按返回" : "短按确定：确认收到 · 长按返回");
}

void nil_ui_set_inbox_hint(const nil_inbox_t *inbox, bool configured) {
    if (!s_card_inbox) return;
    (void)configured;
    uint16_t unread = nil_inbox_unread(inbox);
    if (unread) lv_label_set_text_fmt(s_card_inbox, "长按下：Agent 收件箱 · %u 未读", (unsigned)unread);
    else lv_label_set_text(s_card_inbox, "长按下：Agent 收件箱");
}

void nil_ui_show_card(void) {
    show_page(NIL_PAGE_CARD);
    nil_avatar_rest(&s_avatar);
    show_avatar_frame(s_avatar.clip, 0);
}

void nil_ui_avatar_play(void) {
    if (s_page != NIL_PAGE_CARD || s_recording) return;
    nil_avatar_trigger(&s_avatar, lv_tick_get());
    show_avatar_frame(s_avatar.clip, 0);
    if (s_avatar.playing && s_avatar_timer) {
        lv_timer_reset(s_avatar_timer);
        lv_timer_resume(s_avatar_timer);
    }
}

void nil_ui_set_recording(bool on) {
    if (on == s_recording) return;
    s_recording = on;
    if (s_card_inbox) {
        if (on) lv_obj_add_flag(s_card_inbox, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(s_card_inbox, LV_OBJ_FLAG_HIDDEN);
    }
    if (on) {
        if (s_avatar_timer) lv_timer_pause(s_avatar_timer);
        nil_avatar_rest(&s_avatar);
        show_avatar_frame(s_avatar.clip, 0);
        lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static const struct tm *clip_local_time(const nil_clip_t *clip, struct tm *local) {
    time_t when = (time_t)clip->epoch;
    return clip->epoch ? localtime_r(&when, local) : NULL;
}

static void set_clip_title(lv_obj_t *label, const nil_clip_t *clip, const struct tm *when) {
    if (clip->title[0]) {
        lv_label_set_text(label, clip->title);
    } else {
        char title[24];
        nil_meta_format_default_title(title, sizeof(title), when);
        lv_label_set_text(label, title);
    }
}

static void row_meta(const nil_clip_t *clip, const struct tm *when, const nil_net_status_t *st,
                     uint16_t active, uint8_t stage, char *buf, size_t len) {
    nil_meta_format_row(buf, len, when, clip->duration_s);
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
    update_net_badge(&st);
    int pinned = nav->recording ? 1 : 0;
    if (count == 0 && !pinned) lv_obj_remove_flag(s_list_empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_list_empty, LV_OBJ_FLAG_HIDDEN);
    uint16_t top = nil_nav_list_top(nav->index, (uint16_t)count, LIST_ROWS - pinned);
    for (int i = 0; i < LIST_ROWS; i++) {
        bool recording_row = i < pinned;
        int idx = top + i - pinned;
        if (!recording_row && idx >= count) {
            lv_obj_add_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        bool sel = !recording_row && idx == nav->index;
        lv_obj_remove_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(s_rows[i], lv_color_hex(sel ? COLOR_SELECT : COLOR_BG), 0);
        lv_obj_set_style_border_color(s_rows[i], lv_color_hex(sel ? COLOR_NEON : COLOR_BG), 0);
        if (recording_row) {
            lv_label_set_text(s_row_title[i], RECORDING_TEXT);
            lv_label_set_text(s_row_meta[i], "");
            continue;
        }
        struct tm local;
        const struct tm *when = clip_local_time(&clips[idx], &local);
        set_clip_title(s_row_title[i], &clips[idx], when);
        char buf[64];
        row_meta(&clips[idx], when, &st, active, stage, buf, sizeof(buf));
        lv_label_set_text(s_row_meta[i], buf);
    }
}

void nil_ui_show_detail(const nil_clip_t *clip, const nil_nav_t *nav) {
    show_page(NIL_PAGE_DETAIL);
    nil_ui_set_detail_clip(clip);
    nil_ui_update_actions(nav);
}

void nil_ui_set_detail_clip(const nil_clip_t *clip) {
    s_clip_bytes = clip->data_bytes;
    struct tm local;
    set_clip_title(s_clip_title, clip, clip_local_time(clip, &local));
    char buf[16], total[20];
    fmt_time(buf, sizeof(buf), clip->duration_s);
    snprintf(total, sizeof(total), "/ %s", buf);
    lv_label_set_text(s_total, total);
    s_last_pos = UINT32_MAX;
    s_last_playing = -1;
    nil_ui_update_playback();
}

void nil_ui_update_playback(void) {
    if (s_page != NIL_PAGE_DETAIL) return;
    playback_tick(s_playback_timer);
    if (nil_audio_is_playing() && s_playback_timer) lv_timer_resume(s_playback_timer);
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
    if (s_page != NIL_PAGE_NET) return;
    nil_net_status_t st;
    nil_net_status(&st);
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
    if (s_toast_timer) {
        lv_timer_reset(s_toast_timer);
        lv_timer_resume(s_toast_timer);
    }
}

void nil_ui_set_battery(int percent) {
    if (percent == s_battery_pct) return;
    s_battery_pct = percent;
    if (s_page == NIL_PAGE_CARD) return;
    place_status();
}
