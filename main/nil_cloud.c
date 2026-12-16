// main/nil_cloud.c - see nil_cloud.h.
#include "nil_cloud.h"
#include "nil_audio.h"
#include "nil_b64.h"
#include "nil_json.h"
#include "nil_meta.h"
#include "nil_net.h"
#include "nil_store.h"
#include "nil_wav.h"

#if __has_include("nil_secrets.h")
#include "nil_secrets.h"
#endif
#ifndef NIL_VOLC_API_KEY
#define NIL_VOLC_API_KEY ""
#endif
#ifndef NIL_LLM_BASE_URL
#define NIL_LLM_BASE_URL ""
#endif
#ifndef NIL_LLM_API_KEY
#define NIL_LLM_API_KEY ""
#endif
#ifndef NIL_LLM_MODEL
#define NIL_LLM_MODEL ""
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
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *TAG = "nil_cloud";

#define ASR_URL          "https://openspeech.bytedance.com/api/v3/auc/bigmodel/recognize/flash"
#define ASR_RESOURCE     "volc.seedasr.auc"
#define ASR_SILENCE      "20000003"            // X-Api-Status-Code for audio without speech
#define ASR_TIMEOUT_MS   120000
#define LLM_URL          NIL_LLM_BASE_URL "/chat/completions"
#define LLM_TIMEOUT_MS   90000
#define LLM_MAX_TOKENS   2000                  // reasoning models think before answering
#define POLL_MS          60000
#define RETRY_MIN_MS     30000
#define RETRY_MAX_MS     (30 * 60 * 1000)
#define MAX_REJECTS      3
#define MAX_FAILED       16
#define READ_CHUNK       1536                  // whole Base64 groups
#define TEXT_CHUNK       512
#define CONTENT_MAX      4096
#define SUMMARY_MAX      3072
#define TITLE_MAX        96
#define MIN_AUDIO_BYTES  (NIL_STORE_BYTES_PER_SEC / 2)
#define TASK_STACK       8192

static const char SYSTEM_PROMPT[] =
    "你是录音纪要助手。根据用户给出的录音转写，只输出一个 JSON 对象，不要代码块，不要其他文字。"
    "格式：{\"title\":\"不超过8个汉字的短标题\",\"summary\":\"纪要\"}。"
    "纪要先用一句话概括，再分条列出要点和待办，每条单独一行并以「- 」开头，总共不超过300字。";

static nil_cloud_cb_t s_cb;
static TaskHandle_t s_task;
static volatile uint16_t s_active_id;
static volatile uint8_t s_active_stage;
static volatile bool s_time_fix;
static volatile bool s_clear_failed;
static uint16_t s_failed[MAX_FAILED];
static int s_failed_count;
static uint16_t s_reject_id;
static int s_rejects;
static uint32_t s_retry_ms = RETRY_MIN_MS;
static uint32_t s_retry_at;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void emit(void) {
    if (s_cb) s_cb();
}

static void set_activity(uint16_t id, uint8_t stage) {
    s_active_id = id;
    s_active_stage = stage;
    emit();
}

static bool keys_ok(void) {
    return NIL_VOLC_API_KEY[0] && NIL_LLM_API_KEY[0] && NIL_LLM_BASE_URL[0] && NIL_LLM_MODEL[0];
}

static bool wav_exists(uint16_t id) {
    char path[32];
    struct stat st;
    nil_store_path(id, path, sizeof(path));
    return stat(path, &st) == 0;
}

static void remove_sidecars(uint16_t id) {
    static const char *const EXT[] = { "INF", "TXT", "DOC" };
    char path[32];
    for (size_t i = 0; i < sizeof(EXT) / sizeof(EXT[0]); i++) {
        nil_store_side_path(id, EXT[i], path, sizeof(path));
        unlink(path);
    }
}

// ---------------------------------------------------------------- HTTP helpers
typedef struct {
    char api_status[16];
} http_ctx_t;

static esp_err_t on_http_event(esp_http_client_event_t *e) {
    http_ctx_t *ctx = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_HEADER && ctx && e->header_key && e->header_value &&
        strcasecmp(e->header_key, "X-Api-Status-Code") == 0) {
        strlcpy(ctx->api_status, e->header_value, sizeof(ctx->api_status));
    }
    return ESP_OK;
}

static esp_http_client_handle_t http_open(const char *url, int timeout_ms, http_ctx_t *ctx) {
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = timeout_ms,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_http_event,
        .user_data = ctx,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (c) esp_http_client_set_header(c, "Content-Type", "application/json");
    return c;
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

// Log the start of an error body to explain a rejection (no secrets in it).
static void log_rejection(esp_http_client_handle_t c, const char *what, int status, const char *api) {
    char body[200];
    int n = esp_http_client_read(c, body, sizeof(body) - 1);
    body[n > 0 ? n : 0] = '\0';
    ESP_LOGE(TAG, "%s rejected: HTTP %d %s %s", what, status, api ? api : "", body);
}

static void request_id(char out[37]) {
    uint8_t r[16];
    esp_fill_random(r, sizeof(r));
    r[6] = (r[6] & 0x0F) | 0x40;
    r[8] = (r[8] & 0x3F) | 0x80;
    snprintf(out, 37, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12],
             r[13], r[14], r[15]);
}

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

typedef struct {
    FILE *f;
    size_t written;
    bool failed;
} filesink_t;

static void file_sink(void *ctx, const char *data, size_t len) {
    filesink_t *s = ctx;
    if (s->failed) return;
    if (fwrite(data, 1, len, s->f) != len) s->failed = true;
    s->written += len;
}

// ---------------------------------------------------------------- speech recognition
// Upload the recording and save result.text as R####.TXT. ESP_ERR_INVALID_RESPONSE
// means the service answered but refused or garbled the request.
static esp_err_t transcribe(uint16_t id, bool *empty) {
    static const char HEAD[] =
        "{\"user\":{\"uid\":\"nil-passport\"},\"audio\":{\"format\":\"wav\",\"data\":\"";
    static const char TAIL[] =
        "\"},\"request\":{\"model_name\":\"bigmodel\",\"enable_itn\":true,\"enable_punc\":true}}";
    *empty = false;
    char wav[32], txt[32];
    nil_store_path(id, wav, sizeof(wav));
    nil_store_side_path(id, "TXT", txt, sizeof(txt));
    struct stat st;
    if (stat(wav, &st) != 0) return ESP_ERR_NOT_FOUND;
    uint32_t data = st.st_size > NIL_WAV_HEADER_BYTES ? (uint32_t)(st.st_size - NIL_WAV_HEADER_BYTES) : 0;
    data -= data % 2;
    if (data < MIN_AUDIO_BYTES) {
        *empty = true;
        return ESP_OK;
    }

    esp_err_t err = ESP_FAIL;
    http_ctx_t ctx = { 0 };
    FILE *f = fopen(wav, "rb");
    uint8_t *in = malloc(READ_CHUNK);
    char *out = malloc(nil_b64_len(READ_CHUNK) + 4);
    esp_http_client_handle_t c = http_open(ASR_URL, ASR_TIMEOUT_MS, &ctx);
    FILE *t = NULL;
    if (!f || !in || !out || !c) {
        err = ESP_ERR_NO_MEM;
        goto done;
    }
    char rid[37];
    request_id(rid);
    esp_http_client_set_header(c, "X-Api-Key", NIL_VOLC_API_KEY);
    esp_http_client_set_header(c, "X-Api-Resource-Id", ASR_RESOURCE);
    esp_http_client_set_header(c, "X-Api-Request-Id", rid);
    esp_http_client_set_header(c, "X-Api-Sequence", "-1");

    // The WAV header is rebuilt from the file size, so a recording cut off by a
    // reset (header never finalised) is still sent as valid audio.
    size_t total = strlen(HEAD) + nil_b64_len(NIL_WAV_HEADER_BYTES + data) + strlen(TAIL);
    uint32_t t0 = now_ms();
    if (esp_http_client_open(c, (int)total) != ESP_OK) goto done;
    nil_b64_t b;
    nil_b64_init(&b);
    uint8_t header[NIL_WAV_HEADER_BYTES];
    nil_wav_header(header, data, NIL_STORE_SAMPLE_RATE, 16, 1);
    if (!write_all(c, HEAD, strlen(HEAD))) goto done;
    if (!write_all(c, out, nil_b64_feed(&b, header, sizeof(header), out))) goto done;
    if (fseek(f, NIL_WAV_HEADER_BYTES, SEEK_SET) != 0) goto done;
    for (uint32_t left = data; left > 0;) {
        size_t k = left < READ_CHUNK ? left : READ_CHUNK;
        if (fread(in, 1, k, f) != k) goto done;
        if (!write_all(c, out, nil_b64_feed(&b, in, k, out))) goto done;
        left -= (uint32_t)k;
    }
    if (!write_all(c, out, nil_b64_finish(&b, out))) goto done;
    if (!write_all(c, TAIL, strlen(TAIL))) goto done;
    fclose(f);
    f = NULL;

    if (esp_http_client_fetch_headers(c) < 0) goto done;
    int status = esp_http_client_get_status_code(c);
    if (strcmp(ctx.api_status, ASR_SILENCE) == 0) {
        *empty = true;
        err = ESP_OK;
        goto done;
    }
    if (status != 200) {
        log_rejection(c, "speech", status, ctx.api_status);
        err = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    t = fopen(txt, "wb");
    if (!t) goto done;
    filesink_t sink = { .f = t };
    const char *path[] = { "result", "text" };
    nil_json_pick_t pick;
    nil_json_pick_init(&pick, path, 2, file_sink, &sink);
    nil_json_result_t r = NIL_JSON_RUNNING;
    while (r == NIL_JSON_RUNNING) {
        int n = esp_http_client_read(c, out, (int)nil_b64_len(READ_CHUNK));
        if (n < 0) goto done;
        if (n == 0) break;
        r = nil_json_pick_feed(&pick, out, (size_t)n);
    }
    if (fclose(t) != 0) sink.failed = true;
    t = NULL;
    if (r != NIL_JSON_FOUND) {
        ESP_LOGE(TAG, "speech answer has no text (%d, api %s)", (int)r, ctx.api_status);
        err = r == NIL_JSON_RUNNING ? ESP_FAIL : ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    if (sink.failed) goto done;
    *empty = sink.written == 0;
    err = ESP_OK;
    ESP_LOGI(TAG, "R%04u transcribed: %u s audio, %u bytes text, %u ms", id,
             (unsigned)(data / NIL_STORE_BYTES_PER_SEC), (unsigned)sink.written,
             (unsigned)(now_ms() - t0));

done:
    if (t) fclose(t);
    if (f) fclose(f);
    if (c) esp_http_client_cleanup(c);
    free(in);
    free(out);
    return err;
}

// ---------------------------------------------------------------- minutes
static esp_err_t summarize(uint16_t id, char *title, size_t title_size, char *summary,
                           size_t summary_size) {
    static const char USER_HEAD[] = "\"},{\"role\":\"user\",\"content\":\"转写：";
    static const char TAIL[] = "\"}]}";
    title[0] = summary[0] = '\0';
    char txt[32];
    nil_store_side_path(id, "TXT", txt, sizeof(txt));
    FILE *f = fopen(txt, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    esp_err_t err = ESP_FAIL;
    http_ctx_t ctx = { 0 };
    char *chunk = malloc(TEXT_CHUNK);
    char *esc = malloc(TEXT_CHUNK * 6);
    char *head = NULL;
    char *content = malloc(CONTENT_MAX);
    esp_http_client_handle_t c = NULL;
    if (!chunk || !esc || !content) {
        err = ESP_ERR_NO_MEM;
        goto done;
    }

    size_t text_len = 0;
    for (size_t n; (n = fread(chunk, 1, TEXT_CHUNK, f)) > 0;) text_len += nil_json_escaped_len(chunk, n);
    rewind(f);
    size_t sys_len = nil_json_escaped_len(SYSTEM_PROMPT, strlen(SYSTEM_PROMPT));
    static const char HEAD_FMT[] =
        "{\"model\":\"%s\",\"max_tokens\":%d,\"stream\":false,"
        "\"messages\":[{\"role\":\"system\",\"content\":\"";
    size_t head_size = sizeof(HEAD_FMT) + strlen(NIL_LLM_MODEL) + 16 + sys_len;
    head = malloc(head_size);
    if (!head) {
        err = ESP_ERR_NO_MEM;
        goto done;
    }
    int head_len = snprintf(head, head_size, HEAD_FMT, NIL_LLM_MODEL, LLM_MAX_TOKENS);
    head_len += (int)nil_json_escape(SYSTEM_PROMPT, strlen(SYSTEM_PROMPT), head + head_len);

    c = http_open(LLM_URL, LLM_TIMEOUT_MS, &ctx);
    if (!c) {
        err = ESP_ERR_NO_MEM;
        goto done;
    }
    esp_http_client_set_header(c, "Authorization", "Bearer " NIL_LLM_API_KEY);
    size_t total = (size_t)head_len + strlen(USER_HEAD) + text_len + strlen(TAIL);
    uint32_t t0 = now_ms();
    if (esp_http_client_open(c, (int)total) != ESP_OK) goto done;
    if (!write_all(c, head, (size_t)head_len) || !write_all(c, USER_HEAD, strlen(USER_HEAD))) goto done;
    for (size_t n; (n = fread(chunk, 1, TEXT_CHUNK, f)) > 0;) {
        if (!write_all(c, esc, nil_json_escape(chunk, n, esc))) goto done;
    }
    if (!write_all(c, TAIL, strlen(TAIL))) goto done;

    if (esp_http_client_fetch_headers(c) < 0) goto done;
    int status = esp_http_client_get_status_code(c);
    if (status != 200) {
        log_rejection(c, "minutes", status, NULL);
        err = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    strbuf_t got = { .buf = content, .size = CONTENT_MAX };
    content[0] = '\0';
    const char *path[] = { "choices", "message", "content" };
    nil_json_pick_t pick;
    nil_json_pick_init(&pick, path, 3, strbuf_sink, &got);
    nil_json_result_t r = NIL_JSON_RUNNING;
    while (r == NIL_JSON_RUNNING) {
        int n = esp_http_client_read(c, esc, TEXT_CHUNK * 6);
        if (n < 0) goto done;
        if (n == 0) break;
        r = nil_json_pick_feed(&pick, esc, (size_t)n);
    }
    if (r != NIL_JSON_FOUND || got.len == 0) {
        ESP_LOGE(TAG, "minutes answer has no content (%d)", (int)r);
        err = r == NIL_JSON_RUNNING ? ESP_FAIL : ESP_ERR_INVALID_RESPONSE;
        goto done;
    }

    // The content should be {"title":...,"summary":...}, possibly inside a code fence.
    const char *obj = strchr(content, '{');
    if (obj) {
        const char *tpath[] = { "title" };
        const char *spath[] = { "summary" };
        strbuf_t tb = { .buf = title, .size = title_size };
        strbuf_t sb = { .buf = summary, .size = summary_size };
        nil_json_pick_init(&pick, tpath, 1, strbuf_sink, &tb);
        nil_json_pick_feed(&pick, obj, strlen(obj));
        nil_json_pick_init(&pick, spath, 1, strbuf_sink, &sb);
        nil_json_pick_feed(&pick, obj, strlen(obj));
    }
    if (summary[0] == '\0') strlcpy(summary, content, summary_size);
    err = ESP_OK;
    ESP_LOGI(TAG, "R%04u minutes: %u bytes, %u ms", id, (unsigned)strlen(summary),
             (unsigned)(now_ms() - t0));

done:
    if (c) esp_http_client_cleanup(c);
    fclose(f);
    free(chunk);
    free(esc);
    free(head);
    free(content);
    return err;
}

// Minutes, then the transcript (when there is one), for the reader.
static esp_err_t write_doc(uint16_t id, const char *summary, bool transcript) {
    char doc[32], txt[32];
    nil_store_side_path(id, "DOC", doc, sizeof(doc));
    nil_store_side_path(id, "TXT", txt, sizeof(txt));
    FILE *out = fopen(doc, "wb");
    if (!out) return ESP_FAIL;
    bool ok = fputs("【纪要】\n", out) >= 0 && fputs(summary, out) >= 0;
    FILE *in = transcript ? fopen(txt, "rb") : NULL;
    if (in) {
        char buf[TEXT_CHUNK];
        ok = ok && fputs("\n\n【转写】\n", out) >= 0;
        for (size_t n; ok && (n = fread(buf, 1, sizeof(buf), in)) > 0;) {
            ok = fwrite(buf, 1, n, out) == n;
        }
        fclose(in);
    }
    ok = fclose(out) == 0 && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

// ---------------------------------------------------------------- jobs
static esp_err_t process(uint16_t id, uint8_t state) {
    nil_meta_t meta;
    nil_store_meta_read(id, &meta);
    esp_err_t err = ESP_OK;
    char *summary = NULL;
    ESP_LOGI(TAG, "R%04u start (state %u), heap %u", id, state,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
    if (state == NIL_META_PENDING) {
        set_activity(id, NIL_STAGE_TRANSCRIBE);
        bool empty = false;
        err = transcribe(id, &empty);
        if (err != ESP_OK || !wav_exists(id)) goto done;
        if (empty) {
            write_doc(id, "未识别到语音内容。", false);
            meta.title[0] = '\0';
            meta.state = NIL_META_DONE;
            err = nil_store_meta_write(id, &meta);
            goto done;
        }
        meta.state = NIL_META_TRANSCRIBED;
        write_doc(id, "（纪要生成中）", true);
        err = nil_store_meta_write(id, &meta);
        if (err != ESP_OK) goto done;
    }
    set_activity(id, NIL_STAGE_SUMMARIZE);
    char title[TITLE_MAX];
    summary = malloc(SUMMARY_MAX);
    if (!summary) {
        err = ESP_ERR_NO_MEM;
        goto done;
    }
    err = summarize(id, title, sizeof(title), summary, SUMMARY_MAX);
    if (err == ESP_ERR_NOT_FOUND && wav_exists(id)) {
        // The transcript is gone: transcribe again.
        meta.state = NIL_META_PENDING;
        err = nil_store_meta_write(id, &meta);
        goto done;
    }
    if (err != ESP_OK || !wav_exists(id)) goto done;
    err = write_doc(id, summary, true);
    if (err != ESP_OK) goto done;
    nil_meta_set_title(&meta, title, strlen(title));
    meta.state = NIL_META_DONE;
    err = nil_store_meta_write(id, &meta);

done:
    free(summary);
    if (!wav_exists(id)) {
        // Deleted meanwhile: drop what this job wrote.
        remove_sidecars(id);
        err = ESP_OK;
    }
    set_activity(0, NIL_STAGE_IDLE);
    return err;
}

static bool is_failed(uint16_t id) {
    for (int i = 0; i < s_failed_count; i++) {
        if (s_failed[i] == id) return true;
    }
    return false;
}

static bool next_job(uint16_t *id, uint8_t *state) {
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return false;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    bool found = false;
    for (int i = n - 1; i >= 0 && !found; i--) {   // oldest first
        uint8_t st = clips[i].state;
        if ((st == NIL_META_PENDING || st == NIL_META_TRANSCRIBED) && !is_failed(clips[i].id)) {
            *id = clips[i].id;
            *state = st;
            found = true;
        }
    }
    free(clips);
    return found;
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

static bool ready(void) {
    return nil_net_online() && !nil_net_provisioning() && !nil_audio_is_recording() &&
           (int32_t)(now_ms() - s_retry_at) >= 0;
}

static void failed_job(uint16_t id, esp_err_t err) {
    ESP_LOGW(TAG, "R%04u failed: %s", id, esp_err_to_name(err));
    if (err == ESP_ERR_INVALID_RESPONSE) {
        s_rejects = id == s_reject_id ? s_rejects + 1 : 1;
        s_reject_id = id;
        if (s_rejects >= MAX_REJECTS) {
            if (s_failed_count < MAX_FAILED) s_failed[s_failed_count++] = id;
            s_rejects = 0;
            emit();
            return;   // move on to the next recording without waiting
        }
    }
    s_retry_at = now_ms() + s_retry_ms;
    s_retry_ms = s_retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : s_retry_ms * 2;
}

static void cloud_task(void *arg) {
    (void)arg;
    uint32_t wait = POLL_MS;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
        if (s_time_fix) {
            s_time_fix = false;
            fix_times();
        }
        if (s_clear_failed) {
            s_clear_failed = false;
            s_failed_count = 0;
            s_rejects = 0;
            s_retry_at = now_ms();
            s_retry_ms = RETRY_MIN_MS;
        }
        while (ready()) {
            uint16_t id;
            uint8_t state;
            if (!next_job(&id, &state)) break;
            esp_err_t err = process(id, state);
            if (err == ESP_OK) {
                s_retry_ms = RETRY_MIN_MS;
                if (id == s_reject_id) s_rejects = 0;
            } else {
                failed_job(id, err);
            }
        }
        int32_t until_retry = (int32_t)(s_retry_at - now_ms());
        wait = until_retry > 0 && until_retry < POLL_MS ? (uint32_t)until_retry : POLL_MS;
    }
}

// ---------------------------------------------------------------- public
esp_err_t nil_cloud_init(nil_cloud_cb_t cb) {
    s_cb = cb;
    if (nil_store_ready()) {
        nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
        int n = clips ? nil_store_scan(clips, NIL_STORE_MAX_CLIPS) : 0;
        for (int i = 0; i < n; i++) {
            if (clips[i].state != NIL_META_RECORDING) continue;
            nil_meta_t m;
            nil_store_meta_read(clips[i].id, &m);
            m.state = NIL_META_PENDING;
            nil_store_meta_write(clips[i].id, &m);
        }
        free(clips);
    }
    if (!keys_ok()) {
        ESP_LOGW(TAG, "no keys in main/nil_secrets.h; recordings stay untranscribed");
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

void nil_cloud_retry_failed(void) {
    s_clear_failed = true;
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

bool nil_cloud_failed(uint16_t id) {
    return is_failed(id);
}
