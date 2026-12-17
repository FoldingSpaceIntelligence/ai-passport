// main/main.c - Nil Passport: an animated name card that records voice memos.
//
// Pages and keys are defined in nil_nav.h. Button callbacks only enqueue; the
// input task runs the state machine, talks to storage and audio, and takes the
// LVGL lock for screen updates. It also owns the backlight: long UP on the card
// cycles the brightness level (kept in NVS) and the screen dims when idle.
// Saved recordings are transcribed and summarised in the background
// (nil_cloud.h) once Wi-Fi is set up from the Wi-Fi page (nil_net.h).
//
// Bluetooth setup does not fit in RAM beside storage, audio and the cloud
// worker, so the Wi-Fi page is a separate boot: opening it restarts into a
// setup mode that starts only the screen, Wi-Fi and BLUFI, and leaving it (or a
// phone completing setup) restarts back into the normal mode.
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"
#include "nil_audio.h"
#include "nil_backlight.h"
#include "nil_cloud.h"
#include "nil_nav.h"
#include "nil_net.h"
#include "nil_reader.h"
#include "nil_store.h"
#include "nil_ui.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <stdlib.h>

static const char *TAG = "nil_passport";

#define INPUT_QUEUE_DEPTH 12
#define LOCK_MS 500
#define BATTERY_PERIOD_MS 30000
#define BACKLIGHT_IDLE_MS 30000
#define BACKLIGHT_POLL_MS 250
#define NET_IDLE_MS       (10 * 60 * 1000)   // close Wi-Fi setup when no phone came
#define NET_MAX_MS        (20 * 60 * 1000)   // and in any case after this long
#define NVS_NAMESPACE "nil"
#define NVS_KEY_LEVEL "bl_level"
#define NVS_KEY_SETUP "setup"
#define SETUP_DONE_MS     3000               // let the phone read the result first

typedef enum {
    INPUT_KEY = 0,
    INPUT_AUDIO,
    INPUT_NET,
    INPUT_CLOUD,
} input_kind_t;

typedef struct {
    input_kind_t kind;
    union {
        nil_key_t key;
        nil_audio_event_t audio;
        nil_net_event_t net;
    };
} input_t;

static QueueHandle_t s_inputs;
static volatile bool s_ready;
static nil_nav_t s_nav;
static nil_clip_t *s_clips;   // NIL_STORE_MAX_CLIPS entries, newest first
static int s_clip_count;
static nil_backlight_t s_backlight;
static int s_backlight_pct = -1;
static bool s_nvs_ok;
static bool s_was_online;
static nil_reader_t s_reader;
static bool s_setup_mode;
static bool s_phone_seen;          // setup mode: a phone connected this boot
static uint32_t s_restart_at_ms;   // setup mode: restart when non-zero and reached
static char s_page_text[NIL_READER_PAGE_BYTES];

// ---------------------------------------------------------------- helpers
static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void apply_backlight(void) {
    int pct = nil_backlight_percent(&s_backlight, now_ms());
    if (pct == s_backlight_pct) return;
    bsp_display_backlight((uint8_t)pct);
    s_backlight_pct = pct;
}

static uint8_t load_backlight_level(void) {
    uint8_t level = NIL_BACKLIGHT_MID;
    nvs_handle_t h;
    if (s_nvs_ok && nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_u8(h, NVS_KEY_LEVEL, &level);
        nvs_close(h);
    }
    return level;
}

static void save_backlight_level(uint8_t level) {
    nvs_handle_t h;
    if (!s_nvs_ok || nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u8(h, NVS_KEY_LEVEL, level) == ESP_OK) (void)nvs_commit(h);
    nvs_close(h);
}

static bool take_setup_flag(void) {
    uint8_t flag = 0;
    nvs_handle_t h;
    if (!s_nvs_ok || nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    if (nvs_get_u8(h, NVS_KEY_SETUP, &flag) == ESP_OK) {
        // Cleared before use so a crash in setup mode cannot trap the device there.
        (void)nvs_erase_key(h, NVS_KEY_SETUP);
        (void)nvs_commit(h);
    }
    nvs_close(h);
    return flag != 0;
}

static void restart_into(bool setup) {
    nvs_handle_t h;
    if (setup && s_nvs_ok && nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_u8(h, NVS_KEY_SETUP, 1) == ESP_OK) (void)nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGI(TAG, "restarting into %s mode", setup ? "Wi-Fi setup" : "normal");
    if (!s_setup_mode) nil_audio_stop();
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
}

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
        nil_cloud_kick();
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
        uint16_t active;
        uint8_t stage;
        nil_cloud_activity(&active, &stage);
        if (active == id) {
            toast(NIL_TOAST_DELETE_BUSY);
            break;
        }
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

// ---------------------------------------------------------------- reader
static const char *reader_title(void) {
    return s_nav.action == NIL_ACTION_TRANSCRIPT ? "转写" : "纪要";
}

static void show_reader_page(void) {
    nil_reader_render(&s_reader, s_page_text, sizeof(s_page_text));
    nil_ui_show_reader(reader_title(), s_page_text, s_reader.page, s_reader.pages);
}

// Why a recording has no minutes or transcript to show yet.
static const char *missing_text(const nil_clip_t *clip) {
    switch ((nil_meta_state_t)clip->state) {
    case NIL_META_UPLOADED: return "云端正在处理，\n完成后会自动取回。";
    case NIL_META_FAILED:   return "云端处理失败。";
    case NIL_META_GONE:     return "这条录音已在云端删除。";
    case NIL_META_DONE:     return "没有内容。";
    default:
        return nil_cloud_blocked() ? "无法上传：\n设备令牌缺失或无效。"
                                   : "还没有上传。\n联网后会自动上传并生成。";
    }
}

static void open_reader(void) {
    const nil_clip_t *clip = open_clip();
    nil_reader_close(&s_reader);
    if (!clip || !bsp_lvgl_lock(LOCK_MS * 4)) return;
    const char *ext = s_nav.action == NIL_ACTION_TRANSCRIPT ? "TXT" : "SUM";
    // The layout reads the reader font, so it runs under the LVGL lock.
    if (nil_reader_open(&s_reader, clip->id, ext, NIL_UI_READER_WIDTH, NIL_UI_READER_LINES,
                        nil_ui_reader_width, NULL)) {
        show_reader_page();
    } else {
        nil_ui_show_reader(reader_title(), missing_text(clip), 0, 0);
    }
    bsp_lvgl_unlock();
}

static void turn_page(int delta) {
    int page = (int)s_reader.page + delta;
    if (s_reader.pages == 0 || page < 0 || page >= s_reader.pages) return;
    s_reader.page = (uint16_t)page;
    if (!bsp_lvgl_lock(LOCK_MS)) return;
    show_reader_page();
    bsp_lvgl_unlock();
}

// ---------------------------------------------------------------- keys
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
    case NIL_EFFECT_BRIGHTNESS: {
        static const nil_toast_t TOASTS[NIL_BACKLIGHT_LEVELS] = {
            NIL_TOAST_BRIGHTNESS_HIGH, NIL_TOAST_BRIGHTNESS_MID, NIL_TOAST_BRIGHTNESS_LOW,
        };
        uint8_t level = nil_backlight_cycle(&s_backlight);
        apply_backlight();
        save_backlight_level(level);
        toast(TOASTS[level]);
        break;
    }
    case NIL_EFFECT_OPEN_READER:
        open_reader();
        break;
    case NIL_EFFECT_READER_PREV:
        turn_page(-1);
        break;
    case NIL_EFFECT_READER_NEXT:
        turn_page(1);
        break;
    case NIL_EFFECT_CLOSE_READER: {
        nil_reader_close(&s_reader);
        const nil_clip_t *clip = open_clip();
        if (clip && bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_show_detail(clip, &s_nav);
            bsp_lvgl_unlock();
        }
        break;
    }
    case NIL_EFFECT_OPEN_NET:
        if (bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_show_net();
            bsp_lvgl_unlock();
        }
        restart_into(true);
        break;
    case NIL_EFFECT_CLOSE_NET:
        restart_into(false);
        break;
    case NIL_EFFECT_NET_FORGET:
        nil_net_forget();
        toast(NIL_TOAST_NET_FORGOTTEN);
        break;
    case NIL_EFFECT_NONE:
        break;
    }
}

static void handle_audio(nil_audio_event_t ev) {
    esp_err_t err = nil_audio_take_error();
    if (ev == NIL_AUDIO_EVENT_RECORD_STOPPED) {
        set_recording(false);
        nil_cloud_kick();
        toast(err == ESP_ERR_NO_MEM ? NIL_TOAST_STORAGE_FULL : NIL_TOAST_RECORD_FAILED);
    } else if (ev == NIL_AUDIO_EVENT_PLAY_FINISHED && err != ESP_OK) {
        toast(NIL_TOAST_PLAY_FAILED);
    }
}

// A recording's processing state changed: redraw what shows it.
static void refresh_clips(void) {
    if (s_nav.page == NIL_PAGE_LIST) {
        rescan();
        show_list();
    } else if (s_nav.page == NIL_PAGE_DETAIL) {
        rescan();
        const nil_clip_t *clip = open_clip();
        if (clip && bsp_lvgl_lock(LOCK_MS)) {
            nil_ui_set_detail_title(clip);
            bsp_lvgl_unlock();
        }
    }
}

static void handle_net(nil_net_event_t ev) {
    if (s_setup_mode) {
        nil_net_status_t st;
        nil_net_status(&st);
        s_phone_seen |= st.phone;
        if (st.online && s_phone_seen && s_restart_at_ms == 0) {
            s_restart_at_ms = now_ms() + SETUP_DONE_MS;
            if (s_restart_at_ms == 0) s_restart_at_ms = 1;
            toast(NIL_TOAST_NET_DONE);
        }
    } else if (ev == NIL_NET_EVENT_TIME) {
        nil_cloud_time_synced();
    } else {
        bool online = nil_net_online();
        if (online != s_was_online) nil_cloud_net_changed(online);
        s_was_online = online;
    }
    if (bsp_lvgl_lock(LOCK_MS)) {
        nil_ui_update_net();
        bsp_lvgl_unlock();
    }
    if (s_nav.page == NIL_PAGE_LIST) show_list();
}

// Wi-Fi setup closes by itself when no phone connects for a while.
static void check_net_idle(void) {
    if (s_restart_at_ms != 0 && (int32_t)(now_ms() - s_restart_at_ms) >= 0) restart_into(false);
    if (s_nav.page != NIL_PAGE_NET) return;
    nil_net_status_t st;
    nil_net_status(&st);
    if ((!st.phone && now_ms() - s_backlight.last_key_ms >= NET_IDLE_MS) ||
        (s_setup_mode && now_ms() >= NET_MAX_MS)) {
        handle_key(NIL_KEY_OK_LONG);
    }
}

// ---------------------------------------------------------------- tasks and callbacks
static void input_task(void *arg) {
    (void)arg;
    input_t in;
    for (;;) {
        if (xQueueReceive(s_inputs, &in, pdMS_TO_TICKS(BACKLIGHT_POLL_MS)) == pdTRUE) {
            switch (in.kind) {
            case INPUT_KEY:
                // Any key wakes a dimmed screen and still does its normal job.
                nil_backlight_key(&s_backlight, now_ms());
                handle_key(in.key);
                break;
            case INPUT_AUDIO:
                handle_audio(in.audio);
                break;
            case INPUT_NET:
                handle_net(in.net);
                break;
            case INPUT_CLOUD:
                refresh_clips();
                break;
            }
        }
        check_net_idle();
        apply_backlight();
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
    else if (ev == BSP_BTN_LONG && btn == BSP_BTN_UP) in.key = NIL_KEY_UP_LONG;
    else if (ev == BSP_BTN_LONG && btn == BSP_BTN_DOWN) in.key = NIL_KEY_DOWN_LONG;
    else return;
    (void)xQueueSend(s_inputs, &in, 0);
}

// Runs on the audio task: enqueue only.
static void on_audio(nil_audio_event_t ev) {
    input_t in = { .kind = INPUT_AUDIO, .audio = ev };
    (void)xQueueSend(s_inputs, &in, 0);
}

// Runs on system tasks (event loop, SNTP): enqueue only.
static void on_net(nil_net_event_t ev) {
    input_t in = { .kind = INPUT_NET, .net = ev };
    (void)xQueueSend(s_inputs, &in, 0);
}

// Runs on the cloud worker: enqueue only.
static void on_cloud(void) {
    input_t in = { .kind = INPUT_CLOUD };
    (void)xQueueSend(s_inputs, &in, 0);
}

void app_main(void) {
    ESP_LOGI(TAG, "Nil Passport starting");
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Only the small settings partition is reset; recordings live in `storage`.
        if (nvs_flash_erase() == ESP_OK) nvs_err = nvs_flash_init();
    }
    s_nvs_ok = nvs_err == ESP_OK;
    if (!s_nvs_ok) ESP_LOGE(TAG, "nvs init failed: %s", esp_err_to_name(nvs_err));
    s_setup_mode = take_setup_flag();
    // Normal mode never starts Bluetooth: hand its reserved RAM to the heap.
    if (!s_setup_mode) nil_net_release_bluetooth();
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
    nil_backlight_init(&s_backlight, load_backlight_level(), BACKLIGHT_IDLE_MS, now_ms());
    apply_backlight();

    if (s_setup_mode) {
        if (!s_nvs_ok || nil_net_init(on_net) != ESP_OK) ESP_LOGE(TAG, "Wi-Fi unavailable");
        nil_net_provision_start();
        s_nav.page = NIL_PAGE_NET;
        if (bsp_lvgl_lock(1000)) {
            nil_ui_show_net();
            bsp_lvgl_unlock();
        }
    } else {
        if (nil_store_init() != ESP_OK) ESP_LOGE(TAG, "storage unavailable; recording disabled");
        if (nil_audio_init(on_audio) != ESP_OK) ESP_LOGE(TAG, "audio worker failed to start");
        if (!s_nvs_ok || nil_net_init(on_net) != ESP_OK) ESP_LOGE(TAG, "Wi-Fi unavailable");
        nil_cloud_init(on_cloud);
    }
    bool battery_ok = bsp_battery_init() == ESP_OK;

    if (xTaskCreate(input_task, "nil_input", 5120, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "input task failed to start");
        return;
    }
    esp_err_t err = bsp_button_init(on_key, NULL);
    if (err != ESP_OK) ESP_LOGE(TAG, "button init failed: %s", esp_err_to_name(err));
    s_ready = true;
    ESP_LOGI(TAG, "ready (%s), heap %u free, %u largest block",
             s_setup_mode ? "Wi-Fi setup" : "normal",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

    // Battery level for the top-right corner; I2C stays out of the LVGL task.
    for (;;) {
        nil_ui_set_battery(battery_ok ? bsp_battery_soc() : -1);
        vTaskDelay(pdMS_TO_TICKS(BATTERY_PERIOD_MS));
    }
}
