// The only entry point in the offline badge build. No NVS or recording mount.
#include "badge.h"
#include "badge_sound.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_display_capture.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nil_backlight.h"
#include <string.h>

static const char *TAG = "badge";
static QueueHandle_t keys;
static badge_t badge;
// The linker reserves this frame. Gameplay never depends on a late 38.4 kB malloc.
static uint16_t game_pixels[NIL_GAME_W * NIL_GAME_H] __attribute__((aligned(4)));
extern const uint8_t card_zh[] asm("_binary_card_zh_bin_start");
extern const uint8_t card_en[] asm("_binary_card_en_bin_start");
extern const uint8_t wechat[] asm("_binary_wechat_code_bin_start");
extern const uint8_t xhs[] asm("_binary_xhs_code_bin_start");

enum { QR_BYTES = 200 * 200 * 2, ROWS = 24, STRIPS = 240 / ROWS, STRIP_SIZE = 8 + 30 * ROWS };
#define IMAGE(src, width, height) { .header = { .magic = LV_IMAGE_HEADER_MAGIC, \
    .cf = LV_COLOR_FORMAT_RGB565, .w = width, .h = height, .stride = (width) * 2 }, \
    .data_size = (width) * (height) * 2, .data = (const uint8_t *)(src) }
static const lv_image_dsc_t frames[] = {
    [CARD_ZH] = IMAGE(card_zh, 240, 320), [CARD_EN] = IMAGE(card_en, 240, 320),
    [WECHAT] = IMAGE(wechat, 200, 200), [XHS] = IMAGE(xhs, 200, 200),
    [GAME] = IMAGE(game_pixels, NIL_GAME_W, NIL_GAME_H),
};
static lv_image_dsc_t strips[2][STRIPS];
static lv_obj_t *image, *game_view, *plain[STRIPS];

static void views_init(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101932), 0);
    image = lv_image_create(screen);
    lv_obj_center(image);
    for (int i = 0; i < STRIPS; ++i) {
        plain[i] = lv_image_create(screen);
        lv_obj_set_pos(plain[i], 0, 40 + i * ROWS);
        for (int id = 0; id < 2; ++id) {
            strips[id][i] = (lv_image_dsc_t){
                .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_I1,
                            .w = 240, .h = ROWS, .stride = 30 },
                .data_size = STRIP_SIZE,
                .data = (id ? xhs : wechat) + QR_BYTES + i * STRIP_SIZE,
            };
        }
    }
    game_view = lv_image_create(screen);
    lv_image_set_src(game_view, &frames[GAME]);
    lv_obj_set_size(game_view, 240, 320);
    lv_image_set_inner_align(game_view, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(game_view, false);
}

static void draw_game(void) {
    nil_game_draw(&badge.game, game_pixels);
    lv_obj_invalidate(game_view);
}

static void show_page(void) {
    bool game = badge.page == GAME;
    bool contrast = badge.high_contrast;
    lv_obj_set_flag(game_view, LV_OBJ_FLAG_HIDDEN, !game);
    lv_obj_set_flag(image, LV_OBJ_FLAG_HIDDEN, game || contrast);
    for (int i = 0; i < STRIPS; ++i) {
        if (contrast) lv_image_set_src(plain[i], &strips[badge.page == XHS][i]);
        lv_obj_set_flag(plain[i], LV_OBJ_FLAG_HIDDEN, !contrast);
    }
    if (game) draw_game();
    else if (!contrast) lv_image_set_src(image, &frames[badge.page]);
}

// Check the real LVGL flush, not just the game model, before turning on the backlight.
// Capture only a few pixels across the sky, title, player and ground.
static uint16_t samples[4][16];
static const int rows[] = { 42, 74, 218, 262 };
static void capture(const bsp_display_capture_area_t *area) {
    for (int i = 0; i < 4; ++i) {
        int y = rows[i] - area->y;
        if (y >= 0 && y < area->h && area->x <= 40 && area->x + area->w >= 56)
            memcpy(samples[i], area->pixels + y * area->stride + (40 - area->x) * 2, sizeof(samples[i]));
    }
}

static bool game_check(void) {
    badge_init(&badge);
    badge_input(&badge, OK_PRESS);
    badge_input(&badge, OK_RELEASE);
    show_page();
    if (badge.page != GAME || !bsp_display_capture_begin(capture)) return false;
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    bsp_display_capture_end();
    int matches = 0;
    for (int i = 0; i < 4; ++i)
        for (int x = 0; x < 16; ++x)
            if (samples[i][x] == game_pixels[rows[i] / 2 * NIL_GAME_W + (40 + x) / 2]) ++matches;
    badge_input(&badge, OK_PRESS);
    badge_input(&badge, OK_RELEASE);
    badge_input(&badge, OK_PRESS);
    nil_game_tick(&badge.game, 100);
    ESP_LOGI(TAG, "game self-test: pixels=%d/64 run=%d lift=%d", matches, badge.game.running, badge.game.lift);
    return matches >= 56 && badge.game.running && badge.game.lift > 0;
}

static void on_button(bsp_btn_t btn, bsp_btn_ev_t ev, void *arg) {
    badge_event_t key;
    if (ev == BSP_BTN_PRESS) key = btn == BSP_BTN_OK ? OK_PRESS : btn == BSP_BTN_UP ? UP_PRESS : DOWN_PRESS;
    else if (btn == BSP_BTN_OK && ev == BSP_BTN_RELEASE) key = OK_RELEASE;
    else if (btn == BSP_BTN_OK && ev == BSP_BTN_LONG) key = OK_HOLD;
    else return;
    (void)xQueueSend(keys, &key, 0);
}

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void badge_task(void *arg) {
    if (!bsp_lvgl_lock(1000)) { ESP_LOGE(TAG, "display lock failed"); vTaskDelete(NULL); return; }
    views_init();
    if (!game_check()) ESP_LOGE(TAG, "game self-test failed");
    badge_init(&badge);
    show_page();
    lv_refr_now(NULL);
    bsp_lvgl_unlock();
    nil_backlight_t light;
    nil_backlight_init(&light, NIL_BACKLIGHT_HIGH, 30000, now_ms());
    bsp_display_backlight(100);
    badge_sound_init();
    if (bsp_button_init(on_button, NULL) != ESP_OK) ESP_LOGE(TAG, "button init failed");
    ESP_LOGI(TAG, "ready: zh, frame=%u heap=%u largest=%u", (unsigned)sizeof(game_pixels),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    uint32_t last = now_ms();
    uint8_t brightness = 100;
    for (;;) {
        bool animate = badge.page == GAME && !badge.game.game_over;
        uint32_t idle = now_ms() - light.last_key_ms;
        TickType_t wait = animate ? pdMS_TO_TICKS(33) : idle < light.idle_ms ?
            pdMS_TO_TICKS(light.idle_ms - idle) : brightness == 100 ? 0 : portMAX_DELAY;
        badge_event_t event;
        bool got = xQueueReceive(keys, &event, wait) == pdTRUE;
        uint32_t now = now_ms();
        badge_page_t prev = badge.page;
        bool contrast = badge.high_contrast;
        if (animate) nil_game_tick(&badge.game, now - last);
        last = now;
        if (got) {
            nil_backlight_key(&light, now);
            badge_input(&badge, event);
        }
        uint8_t target = nil_backlight_percent(&light, now);
        if (brightness != target) bsp_display_backlight(brightness = target);
        bool changed = prev != badge.page || contrast != badge.high_contrast;
        if (prev == GAME && badge.page != GAME) badge_sound(CUE_STOP);
        if (badge.page == GAME) badge_sound(nil_game_take_cue(&badge.game));
        if (changed || animate || (got && badge.page == GAME)) {
            if (!bsp_lvgl_lock(0)) continue;
            if (changed) show_page();
            else draw_game();
            bsp_lvgl_unlock();
            if (changed) ESP_LOGI(TAG, "page=%d", badge.page);
        }
    }
}

void app_main(void) {
    keys = xQueueCreate(16, sizeof(badge_event_t));
    if (!keys || bsp_display_init() != ESP_OK || !bsp_lvgl_init() ||
        xTaskCreate(badge_task, "badge", 9216, NULL, 4, NULL) != pdPASS)
        ESP_LOGE(TAG, "startup failed");
}
