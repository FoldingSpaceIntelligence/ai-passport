// main/nil_store.c - see nil_store.h.
#include "nil_store.h"
#include "nil_wav.h"

#include "esp_log.h"
#include "esp_random.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "wear_levelling.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define BASE_PATH "/rec"
#define PARTITION_LABEL "storage"
// 2025-01-01: anything earlier means the clock has not been set yet.
#define CLOCK_VALID_AFTER 1735689600

static const char *TAG = "nil_store";
static wl_handle_t s_wl = WL_INVALID_HANDLE;
static bool s_ready;
static uint32_t s_boot_id;
static SemaphoreHandle_t s_playback_lock;
static uint16_t s_playing_id;

esp_err_t nil_store_init(void) {
    if (s_ready) return ESP_OK;
    if (!s_playback_lock) s_playback_lock = xSemaphoreCreateMutex();
    if (!s_playback_lock) return ESP_ERR_NO_MEM;
    const esp_vfs_fat_mount_config_t cfg = {
        .format_if_mount_failed = true,
        // Recording or playback, the cloud worker (two files) and the reader.
        // Each open file costs a 4 KB sector cache, so keep this tight.
        .max_files = 4,
        .allocation_unit_size = CONFIG_WL_SECTOR_SIZE,
    };
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(BASE_PATH, PARTITION_LABEL, &cfg, &s_wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mount %s failed: %s", PARTITION_LABEL, esp_err_to_name(err));
        return err;
    }
    s_ready = true;
    ESP_LOGI(TAG, "mounted, %llu bytes free", (unsigned long long)nil_store_free_bytes());
    return ESP_OK;
}

bool nil_store_ready(void) {
    return s_ready;
}

void nil_store_path(uint16_t id, char *buf, size_t len) {
    nil_store_side_path(id, "WAV", buf, len);
}

void nil_store_side_path(uint16_t id, const char *ext, char *buf, size_t len) {
    snprintf(buf, len, BASE_PATH "/R%04u.%s", (unsigned)id, ext);
}

// "R0012.WAV" or "R0012.INF" (any case) -> 12.
static uint16_t parse_id(const char *name, const char *ext) {
    if (toupper((unsigned char)name[0]) != 'R') return 0;
    unsigned id = 0;
    int i = 1;
    for (; i <= 4; i++) {
        if (!isdigit((unsigned char)name[i])) return 0;
        id = id * 10 + (unsigned)(name[i] - '0');
    }
    if (strcasecmp(name + i, ext) != 0) return 0;
    return (uint16_t)id;
}

uint32_t nil_store_audio_size(uint16_t id) {
    char path[32];
    struct stat st;
    nil_store_path(id, path, sizeof(path));
    if (stat(path, &st) != 0 || st.st_size <= NIL_WAV_HEADER_BYTES) return 0;
    uint32_t size = (uint32_t)(st.st_size - NIL_WAV_HEADER_BYTES);
    return size - size % 2;
}

bool nil_store_clip_exists(uint16_t id) {
    char path[32];
    struct stat st;
    nil_store_side_path(id, "INF", path, sizeof(path));
    if (stat(path, &st) == 0) return true;
    nil_store_path(id, path, sizeof(path));
    return stat(path, &st) == 0;
}

int nil_store_scan_before(nil_clip_t *out, int max, uint16_t exclude_id, uint16_t before_id) {
    if (!s_ready || max <= 0) return 0;
    DIR *dir = opendir(BASE_PATH);
    if (!dir) return 0;
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        uint16_t id = parse_id(ent->d_name, ".INF");
        if (!id) id = parse_id(ent->d_name, ".WAV");
        if (!id || id >= before_id || id == exclude_id) continue;
        int at = 0;
        while (at < count && out[at].id > id) at++;
        if (at == max || (at < count && out[at].id == id)) continue;
        if (count < max) count++;
        memmove(out + at + 1, out + at, (size_t)(count - at - 1) * sizeof(out[0]));
        out[at].id = id;
    }
    closedir(dir);
    for (int i = 0; i < count; i++) {
        uint16_t id = out[i].id;
        nil_meta_t meta;
        nil_store_meta_read(id, &meta);
        uint32_t size = nil_store_audio_size(id);
        out[i] = (nil_clip_t){
            .id = id, .data_bytes = size, .epoch = meta.epoch, .state = meta.state,
            .duration_s = size ? size / NIL_STORE_BYTES_PER_SEC : meta.duration_s,
        };
        memcpy(out[i].title, meta.title, sizeof(out[i].title));
    }
    return count;
}

int nil_store_scan(nil_clip_t *out, int max, uint16_t exclude_id) {
    return nil_store_scan_before(out, max, exclude_id, UINT16_MAX);
}

uint16_t nil_store_next_id(void) {
    uint16_t last = 0;
    DIR *dir = s_ready ? opendir(BASE_PATH) : NULL;
    if (!dir) return 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        uint16_t id = parse_id(ent->d_name, ".INF");
        if (!id) id = parse_id(ent->d_name, ".WAV");
        if (id > last) last = id;
    }
    closedir(dir);
    return last < 9999 ? last + 1 : 0;
}

FILE *nil_store_open_playback(uint16_t id) {
    if (!s_ready) return NULL;
    char path[32];
    nil_store_path(id, path, sizeof(path));
    xSemaphoreTake(s_playback_lock, portMAX_DELAY);
    FILE *file = fopen(path, "rb");
    if (file) s_playing_id = id;
    xSemaphoreGive(s_playback_lock);
    return file;
}

void nil_store_close_playback(FILE *file) {
    xSemaphoreTake(s_playback_lock, portMAX_DELAY);
    fclose(file);
    s_playing_id = 0;
    xSemaphoreGive(s_playback_lock);
}

esp_err_t nil_store_delete_audio(uint16_t id) {
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    char path[32];
    nil_store_path(id, path, sizeof(path));
    xSemaphoreTake(s_playback_lock, portMAX_DELAY);
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (s_playing_id != id) result = unlink(path) == 0 || errno == ENOENT ? ESP_OK : ESP_FAIL;
    xSemaphoreGive(s_playback_lock);
    return result;
}

esp_err_t nil_store_delete(uint16_t id) {
    if (!nil_store_clip_exists(id)) return ESP_ERR_NOT_FOUND;
    char path[32];
    if (nil_store_delete_audio(id) != ESP_OK) return ESP_FAIL;
    static const char *const SIDECARS[] = { "INF", "SUM", "TXT", "CHK", "DOC", "TMP" };
    esp_err_t result = ESP_OK;
    for (size_t i = 0; i < sizeof(SIDECARS) / sizeof(SIDECARS[0]); i++) {
        nil_store_side_path(id, SIDECARS[i], path, sizeof(path));
        if (unlink(path) != 0 && errno != ENOENT) result = ESP_FAIL;
    }
    return result;
}

uint64_t nil_store_free_bytes(void) {
    if (!s_ready) return 0;
    uint64_t total = 0, free_bytes = 0;
    if (esp_vfs_fat_info(BASE_PATH, &total, &free_bytes) != ESP_OK) return 0;
    return free_bytes;
}

esp_err_t nil_store_meta_read(uint16_t id, nil_meta_t *m) {
    memset(m, 0, sizeof(*m));
    m->state = NIL_META_PENDING;
    char path[32];
    nil_store_side_path(id, "INF", path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    uint8_t raw[NIL_META_BYTES + 1];
    size_t n = fread(raw, 1, sizeof(raw), f);
    fclose(f);
    if (!nil_meta_decode(raw, n, m)) {
        memset(m, 0, sizeof(*m));
        m->state = NIL_META_PENDING;
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

esp_err_t nil_store_meta_write(uint16_t id, const nil_meta_t *m) {
    char path[32];
    nil_store_side_path(id, "INF", path, sizeof(path));
    uint8_t raw[NIL_META_BYTES];
    nil_meta_encode(m, raw);
    FILE *f = fopen(path, "r+b");
    if (!f && errno == ENOENT) f = fopen(path, "wb");
    if (!f) return ESP_FAIL;
    bool ok = fwrite(raw, 1, sizeof(raw), f) == sizeof(raw);
    ok = ok && fflush(f) == 0 && ftruncate(fileno(f), sizeof(raw)) == 0 && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

// On ESP-IDF, unlinking the current FAT directory entry does not move
// subsequent entries, so this also works for more than one screen of records.
static esp_err_t reclaim_audio(bool discard_unuploaded) {
    DIR *dir = s_ready ? opendir(BASE_PATH) : NULL;
    if (!dir) return ESP_FAIL;
    unsigned removed = 0;
    esp_err_t result = ESP_OK;
    struct dirent *ent;
    for (;;) {
        errno = 0;
        ent = readdir(dir);
        if (!ent) {
            if (errno) result = ESP_FAIL;
            break;
        }
        uint16_t id = parse_id(ent->d_name, ".WAV");
        if (!id) continue;
        nil_meta_t m;
        esp_err_t err = nil_store_meta_read(id, &m);
        if (!discard_unuploaded && (err != ESP_OK || !m.audio_uploaded)) continue;
        if (discard_unuploaded) {
            m.duration_s = nil_store_audio_size(id) / NIL_STORE_BYTES_PER_SEC;
            if (m.state == NIL_META_PENDING || m.state == NIL_META_RECORDING ||
                m.state == NIL_META_REJECTED) m.state = NIL_META_DISCARDED;
            if (nil_store_meta_write(id, &m) != ESP_OK) {
                result = ESP_FAIL;
                continue;
            }
        }
        if (nil_store_delete_audio(id) != ESP_OK) result = ESP_FAIL;
        else removed++;
    }
    closedir(dir);
    if (removed || discard_unuploaded) {
        ESP_LOGI(TAG, "audio cleanup: %u WAV files removed, %llu bytes free%s",
                 removed, (unsigned long long)nil_store_free_bytes(),
                 result == ESP_OK ? "" : " (some files remain)");
    }
    return result;
}

bool nil_store_reclaim_audio(void) {
    return reclaim_audio(false) == ESP_OK;
}

#ifdef NIL_PURGE_EXISTING_AUDIO
esp_err_t nil_store_purge_existing_audio(void) {
    const char *marker = BASE_PATH "/AUDCLR01.OK";
    struct stat st;
    if (stat(marker, &st) == 0) return ESP_OK;
    if (errno != ENOENT || reclaim_audio(true) != ESP_OK) return ESP_FAIL;
    FILE *file = fopen(marker, "wb");
    if (!file) return ESP_FAIL;
    return fclose(file) == 0 ? ESP_OK : ESP_FAIL;
}
#endif

void nil_store_todo_page(const nil_clip_t *clips, int count, uint32_t now,
                         uint16_t first, nil_todo_page_t *page) {
    *page = (nil_todo_page_t){ .first = first };
    if (!s_ready || !now) return;
    for (int i = 0; i < count; i++) {
        const nil_clip_t *clip = &clips[i];
        if (clip->state != NIL_META_DONE || !nil_todo_recent(clip->epoch, now)) continue;
        char path[32];
        nil_store_side_path(clip->id, "SUM", path, sizeof(path));
        FILE *minutes = fopen(path, "rb");
        if (!minutes) continue;
        FILE *checks = NULL;
        bool tried_checks = false;
        nil_todo_section_t section = NIL_TODO_UNLABELED;
        uint32_t line = 0;
        char task[NIL_TODO_TEXT_BYTES];
        while (page->count < UINT16_MAX && nil_todo_next(minutes, &line, &section, task)) {
            uint16_t index = page->count++;
            uint32_t expires = clip->epoch + NIL_TODO_AGE_S;
            if (!page->expires_at || expires < page->expires_at) page->expires_at = expires;
            if (index < first || index - first >= NIL_TODO_ROWS) continue;
            if (!tried_checks) {
                nil_store_side_path(clip->id, "CHK", path, sizeof(path));
                checks = fopen(path, "rb");
                tried_checks = true;
            }
            nil_todo_t *row = &page->rows[index - first];
            row->clip_id = clip->id;
            row->line = line;
            row->checked = nil_todo_check_read(checks, line);
            strcpy(row->text, task);
        }
        if (checks) fclose(checks);
        fclose(minutes);
    }
}

esp_err_t nil_store_todo_check(const nil_todo_t *item, bool checked) {
    if (!s_ready || !item->clip_id || !item->line) return ESP_ERR_INVALID_STATE;
    char path[32];
    nil_store_side_path(item->clip_id, "CHK", path, sizeof(path));
    FILE *file = fopen(path, "r+b");
    if (!file && errno == ENOENT) file = fopen(path, "w+b");
    if (!file) return ESP_FAIL;

    bool ok = nil_todo_check_write(file, item->line, checked);
    ok = fclose(file) == 0 && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

uint32_t nil_store_boot_id(void) {
    while (s_boot_id == 0) s_boot_id = esp_random();
    return s_boot_id;
}

uint32_t nil_store_now(void) {
    time_t now = time(NULL);
    return now > CLOCK_VALID_AFTER ? (uint32_t)now : 0;
}
