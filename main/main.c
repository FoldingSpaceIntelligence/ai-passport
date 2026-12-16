// main/main.c - Nil Passport: an animated name card that records voice memos.
//
// Pages and keys are defined in nil_nav.h. Button callbacks only enqueue; the
// input task runs the state machine, talks to storage and audio, and takes the
// LVGL lock for screen updates.
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"
#include "nil_audio.h"
#include "nil_nav.h"
#include "nil_store.h"
#include "nil_ui.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <stdlib.h>

static const char *TAG = "nil_passport";

#define INPUT_QUEUE_DEPTH 8
#define LOCK_MS 500
#define BATTERY_PERIOD_MS 30000

typedef enum {
    INPUT_KEY = 0,
    INPUT_AUDIO,
} input_kind_t;

typedef struct {
    input_kind_t kind;
    union {
        nil_key_t key;
        nil_audio_event_t audio;
    };
} input_t;

static QueueHandle_t s_inputs;
static volatile bool s_ready;
static nil_nav_t s_nav;
static nil_clip_t *s_clips;   // NIL_STORE_MAX_CLIPS entries, newest first
static int s_clip_count;

// ---------------------------------------------------------------- helpers
static void toast(nil_toast_t t) {
    if (!bsp_lvgl_lock(LOCK_MS)) return;
    nil_ui_toast(t);
    bsp_lvgl_unlock();
}

static void rescan(void) {
    s_clip_count = nil_store_scan(s_clips, NIL_STORE_MAX_CLIPS);
    nil_nav_set_count(&s_nav, (uint16_t)s_clip_count);
}

static void show_list(void) {
    if (!bsp_lvgl_lock(LOCK_MS)) return;
    nil_ui_show_list(s_clips, s_clip_count, &s_nav);
    bsp_lvgl_unlock();
}

static void set_recording(bool on) {
    s_nav.recording = on;
    if (!bsp_lvgl_lock(LOCK_MS)) return;
    nil_ui_set_recording(on);
    bsp_lvgl_unlock();
}

static const nil_clip_t *open_clip(void) {
    return s_nav.index < s_clip_count ? &s_clips[s_nav.index] : NULL;
}

// ---------------------------------------------------------------- effects
static void toggle_recording(void) {
    if (s_nav.recording) {
        nil_audio_record_stop();
        set_recording(false);
        return;
    }
    if (!nil_store_ready()) {
        toast(NIL_TOAST_STORAGE_UNAVAILABLE);
        return;
    }
    esp_err_t err = nil_audio_record_start();
    if (err == ESP_OK) {
        set_recording(true);
    } else {
        ESP_LOGE(TAG, "record start failed: %s", esp_err_to_name(err));
        toast(err == ESP_ERR_NO_MEM ? NIL_TOAST_STORAGE_FULL : NIL_TOAST_RECORD_FAILED);
    }
}

static void run_action(void) {
    const nil_clip_t *clip = open_clip();
    if (!clip) return;
    switch ((nil_action_t)s_nav.action) {
    case NIL_ACTION_PLAY_PAUSE:
        if (nil_audio_is_playing()) {
            nil_audio_pause();
        } else if (nil_audio_play() != ESP_OK) {
            toast(NIL_TOAST_PLAY_FAILED);
        }
        break;
    case NIL_ACTION_BACK_15:
        nil_audio_seek(-15);
        break;
    case NIL_ACTION_FORWARD_15:
        nil_audio_seek(15);
        break;
    case NIL_ACTION_DELETE: {
        uint16_t id = clip->id;
        nil_audio_stop();
        if (nil_store_delete(id) != ESP_OK) {
            toast(NIL_TOAST_DELETE_FAILED);
            break;
        }
        rescan();
        nil_nav_clip_deleted(&s_nav, (uint16_t)s_clip_count);
        show_list();
        break;
    }
    default:
        break;
    }
}

static void handle_key(nil_key_t key) {
    nil_effect_t effect = nil_nav_key(&s_nav, key);
    switch (effect) {
    case NIL_EFFECT_AVATAR_PLAY:
        if (bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_avatar_play();
            bsp_lvgl_unlock();
        }
        break;
    case NIL_EFFECT_RECORD_TOGGLE:
        toggle_recording();
        break;
    case NIL_EFFECT_SHOW_LIST:
        rescan();
        show_list();
        break;
    case NIL_EFFECT_LIST_MOVED:
        show_list();
        break;
    case NIL_EFFECT_OPEN_CLIP: {
        const nil_clip_t *clip = open_clip();
        if (!clip) break;
        nil_audio_select(clip->id, clip->data_bytes);
        if (bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_show_detail(clip, &s_nav);
            bsp_lvgl_unlock();
        }
        break;
    }
    case NIL_EFFECT_ACTION_MOVED:
        if (bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_update_actions(&s_nav);
            bsp_lvgl_unlock();
        }
        break;
    case NIL_EFFECT_RUN_ACTION:
        run_action();
        break;
    case NIL_EFFECT_CLOSE_CLIP:
        nil_audio_stop();
        rescan();
        show_list();
        break;
    case NIL_EFFECT_SHOW_CARD:
        if (bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_show_card();
            bsp_lvgl_unlock();
        }
        break;
    case NIL_EFFECT_NONE:
        break;
    }
}

static void handle_audio(nil_audio_event_t ev) {
    esp_err_t err = nil_audio_take_error();
    if (ev == NIL_AUDIO_EVENT_RECORD_STOPPED) {
        set_recording(false);
        toast(err == ESP_ERR_NO_MEM ? NIL_TOAST_STORAGE_FULL : NIL_TOAST_RECORD_FAILED);
    } else if (ev == NIL_AUDIO_EVENT_PLAY_FINISHED && err != ESP_OK) {
        toast(NIL_TOAST_PLAY_FAILED);
    }
}

// ---------------------------------------------------------------- tasks and callbacks
static void input_task(void *arg) {
    (void)arg;
    input_t in;
    for (;;) {
        if (xQueueReceive(s_inputs, &in, portMAX_DELAY) != pdTRUE) continue;
        if (in.kind == INPUT_KEY) handle_key(in.key);
        else handle_audio(in.audio);
    }
}

// Runs on the shared esp_timer task: enqueue only.
static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    if (!s_ready) return;
    input_t in = { .kind = INPUT_KEY };
    if (ev == BSP_BTN_CLICK && btn == BSP_BTN_UP) in.key = NIL_KEY_UP;
    else if (ev == BSP_BTN_CLICK && btn == BSP_BTN_DOWN) in.key = NIL_KEY_DOWN;
    else if (ev == BSP_BTN_CLICK && btn == BSP_BTN_OK) in.key = NIL_KEY_OK;
    else if (ev == BSP_BTN_LONG && btn == BSP_BTN_OK) in.key = NIL_KEY_OK_LONG;
    else return;
    (void)xQueueSend(s_inputs, &in, 0);
}

// Runs on the audio task: enqueue only.
static void on_audio(nil_audio_event_t ev) {
    input_t in = { .kind = INPUT_AUDIO, .audio = ev };
    (void)xQueueSend(s_inputs, &in, 0);
}

void app_main(void) {
    ESP_LOGI(TAG, "Nil Passport starting");
    bsp_i2c_init();

    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "display/LVGL init failed (MOSI=%d SCLK=%d CS=%d DC=%d BL=%d)",
                 BSP_LCD_MOSI, BSP_LCD_SCLK, BSP_LCD_CS, BSP_LCD_DC, BSP_LCD_BL);
        return;
    }

    nil_nav_init(&s_nav);
    s_clips = calloc(NIL_STORE_MAX_CLIPS, sizeof(nil_clip_t));
    s_inputs = xQueueCreate(INPUT_QUEUE_DEPTH, sizeof(input_t));
    if (!s_clips || !s_inputs) {
        ESP_LOGE(TAG, "out of memory");
        return;
    }

    if (bsp_lvgl_lock(1000)) {
        nil_ui_init();
        bsp_lvgl_unlock();
    }
    bsp_display_backlight(100);

    if (nil_store_init() != ESP_OK) ESP_LOGE(TAG, "storage unavailable; recording disabled");
    if (nil_audio_init(on_audio) != ESP_OK) ESP_LOGE(TAG, "audio worker failed to start");
    bool battery_ok = bsp_battery_init() == ESP_OK;

    if (xTaskCreate(input_task, "nil_input", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "input task failed to start");
        return;
    }
    esp_err_t err = bsp_button_init(on_key, NULL);
    if (err != ESP_OK) ESP_LOGE(TAG, "button init failed: %s", esp_err_to_name(err));
    s_ready = true;
    ESP_LOGI(TAG, "ready");

    // Battery level for the top-right corner; I2C stays out of the LVGL task.
    for (;;) {
        nil_ui_set_battery(battery_ok ? bsp_battery_soc() : -1);
        vTaskDelay(pdMS_TO_TICKS(BATTERY_PERIOD_MS));
    }
}
