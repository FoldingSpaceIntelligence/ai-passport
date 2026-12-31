#include "badge_sound.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static QueueHandle_t cues;
static const char *TAG = "badge_audio";

// A single worker owns the codec. Feed 10 ms blocks, mixing effects into the loop.
static void player(void *arg) {
    bool active = false, draining = false;
    unsigned music = 0, pos = 0;
    nil_game_cue_t effect = CUE_NONE, cue;
    int16_t pcm[GAME_RATE / 100];
    for (;;) {
        TickType_t wait = active ? 0 : draining ? pdMS_TO_TICKS(200) : portMAX_DELAY;
        if (xQueueReceive(cues, &cue, wait) == pdTRUE) {
            if (cue == CUE_STOP) {
                if (active || draining) bsp_audio_sleep();
                active = draining = false;
            } else if (cue == CUE_RUN) {
                if (bsp_audio_init() != ESP_OK || bsp_audio_wake_format(GAME_RATE, 16, 1) != ESP_OK) {
                    ESP_LOGE(TAG, "playback unavailable");
                    active = draining = false;
                    continue;
                }
                bsp_audio_set_volume(65);
                active = true;
                draining = false;
                music = 0;
                effect = CUE_NONE;
            } else if (active) {
                effect = cue;
                pos = 0;
            }
        } else if (draining) {
            bsp_audio_sleep();
            draining = false;
        }
        if (!active) continue;
        for (unsigned i = 0; i < GAME_RATE / 100; ++i) {
            int sample = effect == CUE_LOSS ? 0 : nil_game_sample(CUE_RUN, music++);
            if (effect != CUE_NONE) sample += nil_game_sample(effect, pos++);
            pcm[i] = sample;
        }
        music %= GAME_LOOP;
        if (bsp_audio_write(pcm, sizeof(pcm)) != ESP_OK) {
            ESP_LOGE(TAG, "playback write failed");
            bsp_audio_sleep();
            active = false;
        } else if (effect == CUE_LOSS && pos >= GAME_END) {
            draining = true;
            active = false;
        } else if (effect == CUE_JUMP && pos >= GAME_HOP) effect = CUE_NONE;
    }
}

void badge_sound_init(void) {
    cues = xQueueCreate(8, sizeof(nil_game_cue_t));
    if (!cues || xTaskCreate(player, "game_sound", 6144, NULL, 6, NULL) != pdPASS) {
        if (cues) vQueueDelete(cues);
        cues = NULL;
        ESP_LOGE(TAG, "audio task unavailable");
    }
}

void badge_sound(nil_game_cue_t cue) {
    if (!cues || cue == CUE_NONE) return;
    if (cue == CUE_STOP) xQueueReset(cues);
    if (xQueueSend(cues, &cue, 0) != pdTRUE) ESP_LOGW(TAG, "cue queue full");
}
