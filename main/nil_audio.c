// main/nil_audio.c - see nil_audio.h.
#include "nil_audio.h"
#include "nil_nav.h"
#include "nil_store.h"
#include "nil_wav.h"

#include "bsp_audio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>

static const char *TAG = "nil_audio";

#define READ_SAMPLES     256                 // 32 ms at 8 kHz
#define PLAY_BYTES       1024
#define PLAY_TAIL_MS     200                // up to 180 ms of queued TX DMA at 8 kHz
#define WRITE_CHUNK      2048
#define STREAM_BYTES     (12 * 1024)         // ~0.75 s of 8 kHz audio for Flash erase stalls
#define SYNC_EVERY_BYTES (64 * 1024)
#define FREE_MARGIN      (128 * 1024)
#define MAX_RECORD_BYTES ((uint32_t)NIL_STORE_BYTES_PER_SEC * 30 * 60)
#define PLAY_VOLUME      80
#define CMD_TIMEOUT_MS   4000

typedef enum {
    CMD_REC_START = 1,
    CMD_REC_STOP,
    CMD_SELECT,
    CMD_PLAY,
    CMD_PAUSE,
    CMD_SEEK,
    CMD_STOP,
} cmd_kind_t;

typedef struct {
    cmd_kind_t kind;
    uint16_t id;
    uint32_t bytes;
    int32_t delta_s;
} cmd_t;

typedef enum { MODE_IDLE, MODE_RECORDING, MODE_PLAYING } audio_mode_t;

static nil_audio_event_cb_t s_cb;
static QueueHandle_t s_cmds;
static SemaphoreHandle_t s_ack;
static esp_err_t s_ack_result;
static StreamBufferHandle_t s_stream;
static SemaphoreHandle_t s_drained;
static TaskHandle_t s_writer;
static bool s_play_tail;
static atomic_bool s_drain_request;

static volatile audio_mode_t s_mode = MODE_IDLE;
static volatile uint32_t s_pos;          // playback position in PCM bytes
static volatile uint32_t s_rec_bytes;    // bytes captured in the current recording
static volatile esp_err_t s_error = ESP_OK;
static bool s_codec_ok;

// Owned by the audio task, except s_rec_file which the writer also uses while recording,
// and s_rec_id which the input task reads after the start command is acknowledged.
static FILE *volatile s_rec_file;
static atomic_bool s_write_failed;
static uint32_t s_rec_limit;
static uint16_t s_rec_id;
static FILE *s_play_file;
static uint16_t s_sel_id;
static uint32_t s_sel_bytes;

static void emit(nil_audio_event_t ev, esp_err_t err) {
    s_error = err;
    if (s_cb) s_cb(ev);
}

// ---------------------------------------------------------------- writer task
static void writer_task(void *arg) {
    (void)arg;
    static uint8_t buf[WRITE_CHUNK];
    uint32_t since_sync = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            bool drain = atomic_load(&s_drain_request);
            if (!drain && xStreamBufferBytesAvailable(s_stream) < sizeof(buf)) break;
            size_t n = xStreamBufferReceive(s_stream, buf, sizeof(buf), 0);
            if (!n) {
                if (drain) {
                    atomic_store(&s_drain_request, false);
                    since_sync = 0;
                    xSemaphoreGive(s_drained);
                }
                break;
            }

            FILE *f = s_rec_file;
            if (!f || atomic_load(&s_write_failed)) continue;
            if (fwrite(buf, 1, n, f) != n) {
                atomic_store(&s_write_failed, true);
            } else if ((since_sync += n) >= SYNC_EVERY_BYTES) {
                if (fflush(f) != 0 || fsync(fileno(f)) != 0) {
                    atomic_store(&s_write_failed, true);
                }
                since_sync = 0;
            }
        }
    }
}

static void audio_suspend(void) {
    esp_err_t err = bsp_audio_sleep();
    if (err != ESP_OK) ESP_LOGW(TAG, "audio suspend: %s", esp_err_to_name(err));
}

// ---------------------------------------------------------------- recording
static esp_err_t rec_start(void) {
    if (!s_codec_ok || !nil_store_ready()) return ESP_ERR_INVALID_STATE;
    uint64_t free_bytes = nil_store_free_bytes();
    if (free_bytes < FREE_MARGIN + NIL_STORE_BYTES_PER_SEC) return ESP_ERR_NO_MEM;
    uint64_t limit = free_bytes - FREE_MARGIN;
    s_rec_limit = limit > MAX_RECORD_BYTES ? MAX_RECORD_BYTES : (uint32_t)limit;

    uint16_t id = nil_store_next_id();
    if (!id) return ESP_ERR_NO_MEM;
    char path[32];
    nil_store_path(id, path, sizeof(path));
    FILE *f = fopen(path, "wb");
    if (!f) return ESP_ERR_INVALID_STATE;
    uint8_t header[NIL_WAV_HEADER_BYTES];
    nil_wav_header(header, 0, NIL_STORE_SAMPLE_RATE, 16, 1);
    if (fwrite(header, 1, sizeof(header), f) != sizeof(header)) {
        fclose(f);
        unlink(path);
        return ESP_ERR_INVALID_STATE;
    }
    nil_meta_t meta = {
        .epoch = nil_store_now(),
        .boot_id = nil_store_boot_id(),
        .uptime_s = (uint32_t)(esp_timer_get_time() / 1000000),
        .state = NIL_META_RECORDING,
    };
    if (nil_store_meta_write(id, &meta) != ESP_OK) ESP_LOGW(TAG, "metadata for %u not saved", id);
    if (bsp_audio_wake_format(NIL_STORE_SAMPLE_RATE, 16, 1) != ESP_OK) {
        fclose(f);
        nil_store_delete(id);
        return ESP_FAIL;
    }
    s_rec_id = id;
    atomic_store(&s_write_failed, false);
    s_rec_bytes = 0;
    s_rec_file = f;
    s_mode = MODE_RECORDING;
    ESP_LOGI(TAG, "recording %s, limit %u bytes", path, (unsigned)s_rec_limit);
    return ESP_OK;
}

static esp_err_t rec_finish(void) {
    if (s_mode != MODE_RECORDING) return ESP_OK;
    atomic_store(&s_drain_request, true);
    xTaskNotifyGive(s_writer);
    audio_suspend();
    // The writer still owns the stream and file until it acknowledges the drain.
    xSemaphoreTake(s_drained, portMAX_DELAY);
    FILE *f = s_rec_file;
    s_rec_file = NULL;
    if (!f) {
        s_mode = MODE_IDLE;
        return ESP_FAIL;
    }

    long end = ftell(f);
    uint32_t data = end > NIL_WAV_HEADER_BYTES ? (uint32_t)(end - NIL_WAV_HEADER_BYTES) : 0;
    data -= data % 2;
    uint8_t header[NIL_WAV_HEADER_BYTES];
    nil_wav_header(header, data, NIL_STORE_SAMPLE_RATE, 16, 1);
    bool saved = fseek(f, 0, SEEK_SET) == 0 && fwrite(header, 1, sizeof(header), f) == sizeof(header)
                 && fflush(f) == 0 && fsync(fileno(f)) == 0;
    saved = (fclose(f) == 0) && saved;

    nil_meta_t meta = {0};
    (void)nil_store_meta_read(s_rec_id, &meta);
    meta.state = NIL_META_PENDING;
    meta.duration_s = data / NIL_STORE_BYTES_PER_SEC;
    saved = (nil_store_meta_write(s_rec_id, &meta) == ESP_OK) && saved;
    s_mode = MODE_IDLE;
    ESP_LOGI(TAG, "saved %u bytes (%u s)", (unsigned)data,
             (unsigned)(data / NIL_STORE_BYTES_PER_SEC));
    if (atomic_load(&s_write_failed)) return ESP_ERR_NO_MEM;
    return saved ? ESP_OK : ESP_FAIL;
}

static void rec_step(void) {
    static int16_t samples[READ_SAMPLES];
    if (bsp_audio_read(samples, sizeof(samples)) != ESP_OK) {
        rec_finish();
        emit(NIL_AUDIO_EVENT_RECORD_STOPPED, ESP_FAIL);
        return;
    }
    size_t sent = xStreamBufferSend(s_stream, samples, sizeof(samples), pdMS_TO_TICKS(200));
    s_rec_bytes += sent;
    if (sent != sizeof(samples)) {
        ESP_LOGW(TAG, "writer behind, lost %u bytes", (unsigned)(sizeof(samples) - sent));
        rec_finish();
        emit(NIL_AUDIO_EVENT_RECORD_STOPPED, ESP_FAIL);
        return;
    }
    if (xStreamBufferBytesAvailable(s_stream) >= WRITE_CHUNK) xTaskNotifyGive(s_writer);
    if (atomic_load(&s_write_failed)) {
        rec_finish();
        emit(NIL_AUDIO_EVENT_RECORD_STOPPED, ESP_ERR_NO_MEM);
    } else if (s_rec_bytes >= s_rec_limit) {
        rec_finish();
        emit(NIL_AUDIO_EVENT_RECORD_STOPPED, ESP_ERR_NO_MEM);
    }
}

// ---------------------------------------------------------------- playback
static void play_close(bool finish_tail) {
    if (s_play_file) {
        nil_store_close_playback(s_play_file);
        s_play_file = NULL;
    }
    if (s_mode == MODE_PLAYING || s_play_tail) {
        s_mode = MODE_IDLE;
        s_play_tail = finish_tail;
        if (!finish_tail) audio_suspend();
    }
}

static esp_err_t play_open(void) {
    if (!s_codec_ok || s_sel_id == 0) return ESP_ERR_INVALID_STATE;
    if (s_pos >= s_sel_bytes) s_pos = 0;
    s_play_file = nil_store_open_playback(s_sel_id);
    if (!s_play_file) return ESP_ERR_NOT_FOUND;
    if (fseek(s_play_file, NIL_WAV_HEADER_BYTES + (long)s_pos, SEEK_SET) != 0 ||
        bsp_audio_wake_format(NIL_STORE_SAMPLE_RATE, 16, 1) != ESP_OK) {
        play_close(false);
        return ESP_FAIL;
    }
    bsp_audio_set_volume(PLAY_VOLUME);
    s_mode = MODE_PLAYING;
    return ESP_OK;
}

static void play_step(void) {
    static uint8_t buf[PLAY_BYTES];
    uint32_t left = s_sel_bytes - s_pos;
    size_t want = left < sizeof(buf) ? left : sizeof(buf);
    size_t n = want ? fread(buf, 1, want, s_play_file) : 0;
    n -= n % 2;
    if (n == 0) {
        s_pos = s_sel_bytes;
        play_close(true);
        emit(NIL_AUDIO_EVENT_PLAY_FINISHED, ESP_OK);
        return;
    }
    if (bsp_audio_write(buf, n) != ESP_OK) {
        play_close(false);
        emit(NIL_AUDIO_EVENT_PLAY_FINISHED, ESP_FAIL);
        return;
    }
    s_pos += n;
}

// ---------------------------------------------------------------- commands
static esp_err_t handle(const cmd_t *c) {
    switch (c->kind) {
    case CMD_REC_START:
        play_close(false);
        if (s_mode == MODE_RECORDING) return ESP_OK;
        return rec_start();
    case CMD_REC_STOP:
        return rec_finish();
    case CMD_SELECT:
        play_close(false);
        s_sel_id = c->id;
        s_sel_bytes = c->bytes;
        s_pos = 0;
        return ESP_OK;
    case CMD_PLAY:
        if (s_mode == MODE_RECORDING) return ESP_ERR_INVALID_STATE;
        if (s_mode == MODE_PLAYING) return ESP_OK;
        play_close(false);
        return play_open();
    case CMD_PAUSE:
        play_close(false);
        return ESP_OK;
    case CMD_SEEK: {
        bool was_playing = s_mode == MODE_PLAYING;
        play_close(false);
        s_pos = nil_clip_seek(s_pos, c->delta_s, s_sel_bytes, NIL_STORE_BYTES_PER_SEC, 2);
        if (was_playing && s_pos < s_sel_bytes) return play_open();
        return ESP_OK;
    }
    case CMD_STOP:
        rec_finish();
        play_close(false);
        s_sel_id = 0;
        s_sel_bytes = 0;
        s_pos = 0;
        return ESP_OK;
    }
    return ESP_ERR_INVALID_ARG;
}

static void audio_task(void *arg) {
    (void)arg;
    cmd_t c;
    for (;;) {
        TickType_t wait = 0;
        if (s_mode == MODE_IDLE) {
            wait = s_play_tail ? pdMS_TO_TICKS(PLAY_TAIL_MS) : portMAX_DELAY;
        }
        if (xQueueReceive(s_cmds, &c, wait) == pdTRUE) {
            s_ack_result = handle(&c);
            xSemaphoreGive(s_ack);
            continue;
        }
        if (s_mode == MODE_RECORDING) rec_step();
        else if (s_mode == MODE_PLAYING) play_step();
        else if (s_play_tail) play_close(false);
    }
}

static esp_err_t send(cmd_t c) {
    if (!s_writer) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_ack, 0);
    if (xQueueSend(s_cmds, &c, pdMS_TO_TICKS(CMD_TIMEOUT_MS)) != pdTRUE) return ESP_ERR_TIMEOUT;
    // Once accepted, completion owns the single caller's acknowledgement.
    xSemaphoreTake(s_ack, portMAX_DELAY);
    return s_ack_result;
}

// ---------------------------------------------------------------- public API
esp_err_t nil_audio_init(nil_audio_event_cb_t cb) {
    s_cb = cb;
    s_codec_ok = bsp_audio_init() == ESP_OK;
    if (s_codec_ok) audio_suspend();
    else ESP_LOGE(TAG, "codec init failed; recording and playback disabled");
    s_cmds = xQueueCreate(4, sizeof(cmd_t));
    s_ack = xSemaphoreCreateBinary();
    s_drained = xSemaphoreCreateBinary();
    s_stream = xStreamBufferCreate(STREAM_BYTES, 1);
    if (!s_cmds || !s_ack || !s_drained || !s_stream) return ESP_ERR_NO_MEM;
    if (xTaskCreate(writer_task, "nil_writer", 4096, NULL, 4, &s_writer) != pdPASS) return ESP_ERR_NO_MEM;
    if (xTaskCreate(audio_task, "nil_audio", 4096, NULL, 6, NULL) != pdPASS) {
        vTaskDelete(s_writer);
        s_writer = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t nil_audio_record_start(uint16_t *id) {
    esp_err_t err = send((cmd_t){ .kind = CMD_REC_START });
    if (err == ESP_OK) *id = s_rec_id;
    return err;
}
esp_err_t nil_audio_record_stop(void) { return send((cmd_t){ .kind = CMD_REC_STOP }); }
void nil_audio_select(uint16_t id, uint32_t data_bytes) {
    send((cmd_t){ .kind = CMD_SELECT, .id = id, .bytes = data_bytes });
}
esp_err_t nil_audio_play(void) { return send((cmd_t){ .kind = CMD_PLAY }); }
void nil_audio_pause(void) { send((cmd_t){ .kind = CMD_PAUSE }); }
void nil_audio_seek(int32_t delta_s) { send((cmd_t){ .kind = CMD_SEEK, .delta_s = delta_s }); }
void nil_audio_stop(void) { send((cmd_t){ .kind = CMD_STOP }); }

bool nil_audio_is_recording(void) { return s_mode == MODE_RECORDING; }
bool nil_audio_is_playing(void) { return s_mode == MODE_PLAYING; }
uint32_t nil_audio_pos_bytes(void) { return s_pos; }
uint32_t nil_audio_rec_bytes(void) { return s_rec_bytes; }

esp_err_t nil_audio_take_error(void) {
    esp_err_t e = s_error;
    s_error = ESP_OK;
    return e;
}
