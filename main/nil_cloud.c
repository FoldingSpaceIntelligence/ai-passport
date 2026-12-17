// main/nil_cloud.c - see nil_cloud.h. API: nil-passport-backend docs/openapi.json.
#include "nil_cloud.h"
#include "nil_audio.h"
#include "nil_json.h"
#include "nil_meta.h"
#include "nil_net.h"
#include "nil_store.h"
#include "nil_wav.h"

#if __has_include("nil_secrets.h")
#include "nil_secrets.h"
#endif
#ifndef NIL_API_BASE_URL
#define NIL_API_BASE_URL ""
#endif
#ifndef NIL_DEVICE_TOKEN
#define NIL_DEVICE_TOKEN ""
#endif

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *TAG = "nil_cloud";

#define HTTP_TIMEOUT_MS   30000
#define CHUNK             2048
#define BODY_MAX          768
#define URL_MAX           192
#define KEY_MAX           32
#define POLL_FIRST_MS     4000
#define POLL_MAX_MS       120000
#define FAILED_RECHECK_MS (60 * 60 * 1000)   // the server may have been told to retry
#define RETRY_MIN_MS      15000
#define RETRY_MAX_MS      (30 * 60 * 1000)
#define IDLE_MS           60000
#define TIME_WAIT_MS      60000              // after going online, wait this long for SNTP
#define TASK_STACK        8192

typedef enum {
    RES_OK = 0,
    RES_RETRY,      // network or server trouble: try again later
    RES_AUTH,       // the token was refused
    RES_MISSING,    // the server does not know the recording
    RES_GONE,       // deleted on the server
    RES_REJECTED,   // the server will never accept this upload
} result_t;

static nil_cloud_cb_t s_cb;
static TaskHandle_t s_task;
static volatile uint16_t s_active_id;
static volatile uint8_t s_active_stage;
static volatile bool s_time_fix;
static volatile bool s_blocked;
static volatile bool s_net_up;
static volatile uint32_t s_online_since;
static volatile bool s_net_reset;
static uint32_t s_retry_ms = RETRY_MIN_MS;
static uint32_t s_retry_at;
static uint32_t s_poll_ms = POLL_FIRST_MS;
static uint32_t s_poll_at;
static uint32_t s_failed_check_at;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool due(uint32_t at) {
    return (int32_t)(now_ms() - at) >= 0;
}

static void emit(void) {
    if (s_cb) s_cb();
}

static void set_activity(uint16_t id, uint8_t stage) {
    s_active_id = id;
    s_active_stage = stage;
    emit();
}

static bool wav_exists(uint16_t id) {
    char path[32];
    struct stat st;
    nil_store_path(id, path, sizeof(path));
    return stat(path, &st) == 0;
}

static void remove_sidecars(uint16_t id) {
    static const char *const EXT[] = { "INF", "SUM", "TXT", "TMP" };
    char path[32];
    for (size_t i = 0; i < sizeof(EXT) / sizeof(EXT[0]); i++) {
        nil_store_side_path(id, EXT[i], path, sizeof(path));
        unlink(path);
    }
}

// Stable server-side name of one recording: number, boot and start uptime, so
// a number reused after a deletion still gets a new key.
static void upload_key(uint16_t id, const nil_meta_t *m, char out[KEY_MAX]) {
    snprintf(out, KEY_MAX, "%04u-%08lx-%lx", id, (unsigned long)m->boot_id,
             (unsigned long)m->uptime_s);
}

// ---------------------------------------------------------------- HTTP
static esp_http_client_handle_t http_open(const char *key, const char *suffix,
                                          esp_http_client_method_t method) {
    char url[URL_MAX];
    snprintf(url, sizeof(url), "%s/device/recordings/%s%s", NIL_API_BASE_URL, key, suffix);
    esp_http_client_config_t cfg = {
        .url = url,
        .method = method,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 1536,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (c) esp_http_client_set_header(c, "Authorization", "Bearer " NIL_DEVICE_TOKEN);
    return c;
}

static result_t classify(int status) {
    switch (status) {
    case 200:
    case 201: return RES_OK;
    case 401:
    case 403: return RES_AUTH;
    case 404: return RES_MISSING;
    case 410: return RES_GONE;
    case 409:
    case 413:
    case 415:
    case 422: return RES_REJECTED;
    default:  return RES_RETRY;
    }
}

static bool write_all(esp_http_client_handle_t c, const char *data, size_t len) {
    while (len > 0) {
        int n = esp_http_client_write(c, data, (int)len);
        if (n <= 0) return false;
        data += n;
        len -= (size_t)n;
    }
    return true;
}

// Read the (short) body into buf; returns its length.
static int read_body(esp_http_client_handle_t c, char *buf, int size) {
    int len = 0;
    while (len < size - 1) {
        int n = esp_http_client_read(c, buf + len, size - 1 - len);
        if (n <= 0) break;
        len += n;
    }
    buf[len] = '\0';
    return len;
}

static unsigned free_heap(void) {
    return (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
}

static void pick(const char *json, size_t len, const char *field, char *out, size_t size);

// ---------------------------------------------------------------- upload
static result_t upload(uint16_t id, const nil_meta_t *m, const char *key) {
    char wav[32];
    nil_store_path(id, wav, sizeof(wav));
    struct stat st;
    if (stat(wav, &st) != 0) return RES_MISSING;
    uint32_t data = st.st_size > NIL_WAV_HEADER_BYTES ? (uint32_t)(st.st_size - NIL_WAV_HEADER_BYTES) : 0;
    data -= data % 2;

    result_t r = RES_RETRY;
    FILE *f = fopen(wav, "rb");
    char *buf = malloc(CHUNK);
    esp_http_client_handle_t c = http_open(key, "", HTTP_METHOD_PUT);
    if (!f || !buf || !c) goto done;
    char num[8], when[16];
    snprintf(num, sizeof(num), "%u", id);
    snprintf(when, sizeof(when), "%lu", (unsigned long)m->epoch);
    esp_http_client_set_header(c, "Content-Type", "audio/wav");
    esp_http_client_set_header(c, "X-Recording-Number", num);
    esp_http_client_set_header(c, "X-Recorded-At", when);

    // The header is rebuilt from the file size, so a recording cut off by a
    // reset (header never finalised) still uploads as valid audio.
    uint32_t t0 = now_ms();
    if (esp_http_client_open(c, (int)(NIL_WAV_HEADER_BYTES + data)) != ESP_OK) goto done;
    uint8_t header[NIL_WAV_HEADER_BYTES];
    nil_wav_header(header, data, NIL_STORE_SAMPLE_RATE, 16, 1);
    if (!write_all(c, (const char *)header, sizeof(header))) goto done;
    if (fseek(f, NIL_WAV_HEADER_BYTES, SEEK_SET) != 0) goto done;
    for (uint32_t left = data; left > 0;) {
        size_t k = left < CHUNK ? left : CHUNK;
        if (fread(buf, 1, k, f) != k) goto done;
        if (!write_all(c, buf, k)) goto done;
        left -= (uint32_t)k;
    }
    fclose(f);
    f = NULL;
    if (esp_http_client_fetch_headers(c) < 0) goto done;
    int status = esp_http_client_get_status_code(c);
    // 409: the key already holds other audio; follow what the server has.
    r = status == 409 ? RES_OK : classify(status);
    if (r == RES_OK && status != 409) {
        // Anything else answering 200 (a proxy page, a captive portal) is not the backend.
        char state[16];
        int n = read_body(c, buf, CHUNK);
        pick(buf, (size_t)n, "status", state, sizeof(state));
        if (!state[0]) {
            ESP_LOGW(TAG, "R%04u upload answered without a status; is the backend deployed?", id);
            r = RES_RETRY;
        }
    }
    if (r == RES_OK) {
        ESP_LOGI(TAG, "R%04u uploaded: %u KB in %u ms (HTTP %d)", id, (unsigned)(data / 1024),
                 (unsigned)(now_ms() - t0), status);
    } else {
        read_body(c, buf, 160);
        ESP_LOGW(TAG, "R%04u upload refused: HTTP %d %s", id, status, buf);
    }

done:
    if (f) fclose(f);
    if (c) esp_http_client_cleanup(c);
    free(buf);
    return r;
}

// ---------------------------------------------------------------- results
typedef struct {
    char *buf;
    size_t size;
    size_t len;
} strbuf_t;

static void strbuf_sink(void *ctx, const char *data, size_t len) {
    strbuf_t *s = ctx;
    size_t room = s->size - 1 - s->len;
    if (len > room) len = room;
    memcpy(s->buf + s->len, data, len);
    s->len += len;
    s->buf[s->len] = '\0';
}

static void pick(const char *json, size_t len, const char *field, char *out, size_t size) {
    const char *path[] = { field };
    strbuf_t sb = { .buf = out, .size = size };
    out[0] = '\0';
    nil_json_pick_t p;
    nil_json_pick_init(&p, path, 1, strbuf_sink, &sb);
    nil_json_pick_feed(&p, json, len);
}

// Server state of one recording: status ("uploaded" ... "done", "failed") and title.
static result_t get_state(const char *key, char *status, size_t ssize, char *title, size_t tsize) {
    status[0] = title[0] = '\0';
    char *body = malloc(BODY_MAX);
    esp_http_client_handle_t c = http_open(key, "", HTTP_METHOD_GET);
    result_t r = RES_RETRY;
    int code = -1;
    if (body && c && esp_http_client_open(c, 0) == ESP_OK && esp_http_client_fetch_headers(c) >= 0) {
        code = esp_http_client_get_status_code(c);
        r = classify(code);
        if (r == RES_OK) {
            int n = read_body(c, body, BODY_MAX);
            pick(body, (size_t)n, "status", status, ssize);
            pick(body, (size_t)n, "title", title, tsize);
            if (!status[0]) r = RES_RETRY;
        }
    }
    if (r == RES_RETRY) ESP_LOGW(TAG, "%s: state check failed (HTTP %d)", key, code);
    if (c) esp_http_client_cleanup(c);
    free(body);
    return r;
}

// Save /summary or /transcript as a sidecar, replacing it only when complete.
static result_t download(uint16_t id, const char *key, const char *suffix, const char *ext) {
    char tmp[32], path[32];
    nil_store_side_path(id, "TMP", tmp, sizeof(tmp));
    nil_store_side_path(id, ext, path, sizeof(path));
    char *buf = malloc(CHUNK);
    esp_http_client_handle_t c = http_open(key, suffix, HTTP_METHOD_GET);
    FILE *f = NULL;
    result_t r = RES_RETRY;
    if (!buf || !c || esp_http_client_open(c, 0) != ESP_OK || esp_http_client_fetch_headers(c) < 0) {
        goto done;
    }
    r = classify(esp_http_client_get_status_code(c));
    if (r != RES_OK) goto done;
    r = RES_RETRY;
    f = fopen(tmp, "wb");
    if (!f) goto done;
    for (;;) {
        int n = esp_http_client_read(c, buf, CHUNK);
        if (n < 0) goto done;
        if (n == 0) break;
        if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) goto done;
    }
    if (!esp_http_client_is_complete_data_received(c)) goto done;
    int closed = fclose(f);
    f = NULL;
    if (closed != 0) goto done;
    unlink(path);
    if (rename(tmp, path) == 0) r = RES_OK;

done:
    if (f) fclose(f);
    if (r != RES_OK) unlink(tmp);
    if (c) esp_http_client_cleanup(c);
    free(buf);
    return r;
}

// ---------------------------------------------------------------- jobs
static void retry_later(void) {
    s_retry_at = now_ms() + s_retry_ms;
    s_retry_ms = s_retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : s_retry_ms * 2;
}

static void block(void) {
    if (!s_blocked) ESP_LOGE(TAG, "device token refused; uploads stop until restart");
    s_blocked = true;
    emit();
}

// Returns true when the worker may go on with the next recording.
static bool finish(uint16_t id, nil_meta_t *m, uint8_t new_state, result_t r) {
    if (!wav_exists(id)) {
        remove_sidecars(id);   // deleted meanwhile: drop what this job wrote
        return true;
    }
    if (new_state != m->state) {
        m->state = new_state;
        if (nil_store_meta_write(id, m) != ESP_OK) ESP_LOGE(TAG, "R%04u: INF write failed", id);
    }
    switch (r) {
    case RES_AUTH:  block(); return false;
    case RES_RETRY: retry_later(); return false;
    default:      s_retry_ms = RETRY_MIN_MS; return true;
    }
}

static bool send_pending(uint16_t id, nil_meta_t *m) {
    char key[KEY_MAX];
    upload_key(id, m, key);
    ESP_LOGI(TAG, "R%04u upload as %s, heap %u", id, key, free_heap());
    set_activity(id, NIL_STAGE_UPLOAD);
    result_t r = upload(id, m, key);
    set_activity(0, NIL_STAGE_IDLE);
    uint8_t state = m->state;
    if (r == RES_OK) {
        state = NIL_META_UPLOADED;
        s_poll_ms = POLL_FIRST_MS;
        s_poll_at = now_ms() + POLL_FIRST_MS;
    } else if (r == RES_GONE) {
        state = NIL_META_GONE;
    } else if (r == RES_REJECTED) {
        state = NIL_META_FAILED;
    }
    return finish(id, m, state, r);
}

// Poll one uploaded (or failed) recording. *busy is set while the server is still working.
static bool check_uploaded(uint16_t id, nil_meta_t *m, bool *busy) {
    char key[KEY_MAX], status[16], title[96];
    upload_key(id, m, key);
    result_t r = get_state(key, status, sizeof(status), title, sizeof(title));
    uint8_t state = m->state;
    if (r == RES_MISSING) {
        ESP_LOGW(TAG, "R%04u unknown to the server; uploading again", id);
        state = NIL_META_PENDING;
        r = RES_OK;
    } else if (r == RES_GONE) {
        state = NIL_META_GONE;
    } else if (r == RES_OK && strcmp(status, "done") == 0) {
        set_activity(id, NIL_STAGE_FETCH);
        r = download(id, key, "/summary", "SUM");
        if (r == RES_OK) r = download(id, key, "/transcript", "TXT");
        set_activity(0, NIL_STAGE_IDLE);
        if (r == RES_OK) {
            nil_meta_set_title(m, title, strlen(title));
            state = NIL_META_DONE;
            ESP_LOGI(TAG, "R%04u done: %s", id, m->title);
        }
    } else if (r == RES_OK && strcmp(status, "failed") == 0) {
        state = NIL_META_FAILED;
    } else if (r == RES_OK) {
        state = NIL_META_UPLOADED;
        *busy = true;
    }
    return finish(id, m, state, r);
}

// Give recordings made before the clock was set this boot their real start time.
static void fix_times(void) {
    uint32_t now = nil_store_now();
    if (!now) return;
    uint32_t up = (uint32_t)(esp_timer_get_time() / 1000000);
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    bool changed = false;
    for (int i = 0; i < n; i++) {
        nil_meta_t m;
        if (clips[i].epoch || nil_store_meta_read(clips[i].id, &m) != ESP_OK) continue;
        if (m.boot_id != nil_store_boot_id() || m.uptime_s > up) continue;
        m.epoch = now - (up - m.uptime_s);
        changed |= nil_store_meta_write(clips[i].id, &m) == ESP_OK;
    }
    free(clips);
    if (changed) emit();
}

// An undated recording from this boot waits a little for the network clock.
static bool dated_enough(const nil_meta_t *m) {
    if (m->epoch || nil_store_now() || m->boot_id != nil_store_boot_id()) return true;
    return s_online_since && now_ms() - s_online_since >= TIME_WAIT_MS;
}

static bool can_work(void) {
    return s_net_up && nil_net_online() && !s_blocked && due(s_retry_at);
}

// One pass over the recordings: uploads (oldest first), then due polls.
static void work(void) {
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    bool go = true;
    for (int i = n - 1; i >= 0 && go && can_work(); i--) {
        if (clips[i].state != NIL_META_PENDING || nil_audio_is_recording()) continue;
        nil_meta_t m;
        nil_store_meta_read(clips[i].id, &m);
        if (m.state == NIL_META_PENDING && dated_enough(&m)) go = send_pending(clips[i].id, &m);
    }
    bool poll = due(s_poll_at);
    bool recheck = due(s_failed_check_at);
    if (recheck) s_failed_check_at = now_ms() + FAILED_RECHECK_MS;
    bool busy = false, polled = false;
    for (int i = n - 1; i >= 0 && go && can_work(); i--) {
        uint8_t st = clips[i].state;
        if (!(st == NIL_META_UPLOADED && poll) && !(st == NIL_META_FAILED && recheck)) continue;
        nil_meta_t m;
        nil_store_meta_read(clips[i].id, &m);
        polled |= st == NIL_META_UPLOADED;
        go = check_uploaded(clips[i].id, &m, &busy);
    }
    if (polled) {
        s_poll_ms = busy ? (s_poll_ms * 2 > POLL_MAX_MS ? POLL_MAX_MS : s_poll_ms * 2) : POLL_FIRST_MS;
        s_poll_at = now_ms() + s_poll_ms;
    }
    free(clips);
}

static bool has_uploaded(void) {
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return false;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    bool any = false;
    for (int i = 0; i < n && !any; i++) any = clips[i].state == NIL_META_UPLOADED;
    free(clips);
    return any;
}

static void log_queue(void) {
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    int count[NIL_META_STATE_COUNT] = { 0 };
    for (int i = 0; i < n; i++) count[clips[i].state < NIL_META_STATE_COUNT ? clips[i].state : 0]++;
    free(clips);
    ESP_LOGI(TAG, "%d recordings: %d to upload, %d on the server, %d done, %d failed", n,
             count[NIL_META_PENDING], count[NIL_META_UPLOADED], count[NIL_META_DONE],
             count[NIL_META_FAILED]);
}

static void cloud_task(void *arg) {
    (void)arg;
    uint32_t wait = IDLE_MS;
    log_queue();
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
        if (s_time_fix) {
            s_time_fix = false;
            fix_times();
        }
        if (s_net_reset) {
            s_net_reset = false;
            s_retry_at = now_ms();
            s_retry_ms = RETRY_MIN_MS;
            s_poll_at = now_ms();
        }
        if (can_work()) work();
        wait = IDLE_MS;
        if (s_blocked || !s_net_up) continue;
        if (!due(s_retry_at)) {
            uint32_t left = s_retry_at - now_ms();
            if (left < wait) wait = left;
        } else if (has_uploaded()) {
            uint32_t left = due(s_poll_at) ? 1 : s_poll_at - now_ms();
            if (left < wait) wait = left;
        }
    }
}

// ---------------------------------------------------------------- public
esp_err_t nil_cloud_init(nil_cloud_cb_t cb) {
    s_cb = cb;
    if (nil_store_ready()) {
        nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
        int n = clips ? nil_store_scan(clips, NIL_STORE_MAX_CLIPS) : 0;
        for (int i = 0; i < n; i++) {
            nil_meta_t m;
            esp_err_t err = nil_store_meta_read(clips[i].id, &m);
            char sum[32];
            struct stat st;
            nil_store_side_path(clips[i].id, "SUM", sum, sizeof(sum));
            // Older firmware finished recordings on the device itself (no .SUM):
            // send them to the server like new ones.
            bool legacy = err == ESP_OK && m.state == NIL_META_DONE && stat(sum, &st) != 0;
            if (err == ESP_OK && m.state != NIL_META_RECORDING && !legacy) continue;
            // Cut off by a reset, or made before sidecars existed: queue it with
            // a random boot id so its upload key is unique.
            if (err != ESP_OK) m.boot_id = esp_random();
            m.state = NIL_META_PENDING;
            nil_store_meta_write(clips[i].id, &m);
        }
        free(clips);
    }
    if (!NIL_API_BASE_URL[0] || !NIL_DEVICE_TOKEN[0]) {
        ESP_LOGW(TAG, "no device token in main/nil_secrets.h; recordings stay on the device");
        s_blocked = true;
        return ESP_ERR_INVALID_STATE;
    }
    if (xTaskCreate(cloud_task, "nil_cloud", TASK_STACK, NULL, 3, &s_task) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void nil_cloud_kick(void) {
    if (s_task) xTaskNotifyGive(s_task);
}

void nil_cloud_net_changed(bool online) {
    if (online && !s_net_up) {
        s_online_since = now_ms() | 1;
        s_net_reset = true;
    } else if (!online) {
        s_online_since = 0;
    }
    s_net_up = online;
    nil_cloud_kick();
}

void nil_cloud_time_synced(void) {
    s_time_fix = true;
    nil_cloud_kick();
}

void nil_cloud_activity(uint16_t *id, uint8_t *stage) {
    *id = s_active_id;
    *stage = s_active_stage;
}

bool nil_cloud_blocked(void) {
    return s_blocked;
}
