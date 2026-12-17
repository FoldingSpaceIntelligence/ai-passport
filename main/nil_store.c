// main/nil_store.c - see nil_store.h.
#include "nil_store.h"
#include "nil_wav.h"

#include "esp_log.h"
#include "esp_random.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"

#include <ctype.h>
#include <dirent.h>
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

esp_err_t nil_store_init(void) {
    if (s_ready) return ESP_OK;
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

// "R0012.WAV" (any case) -> 12; 0 when the name is not a recording.
static uint16_t parse_id(const char *name) {
    if (toupper((unsigned char)name[0]) != 'R') return 0;
    unsigned id = 0;
    int i = 1;
    for (; i <= 4; i++) {
        if (!isdigit((unsigned char)name[i])) return 0;
        id = id * 10 + (unsigned)(name[i] - '0');
    }
    if (strcasecmp(name + i, ".WAV") != 0) return 0;
    return (uint16_t)id;
}

static int newest_first(const void *a, const void *b) {
    const nil_clip_t *x = a, *y = b;
    return (int)y->id - (int)x->id;
}

int nil_store_scan(nil_clip_t *out, int max) {
    if (!s_ready || max <= 0) return 0;
    DIR *dir = opendir(BASE_PATH);
    if (!dir) return 0;
    int count = 0;
    struct dirent *ent;
    char path[32];
    while ((ent = readdir(dir)) != NULL && count < max) {
        uint16_t id = parse_id(ent->d_name);
        if (id == 0) continue;
        nil_store_path(id, path, sizeof(path));
        struct stat st;
        if (stat(path, &st) != 0) continue;
        uint32_t size = st.st_size > NIL_WAV_HEADER_BYTES
                      ? (uint32_t)(st.st_size - NIL_WAV_HEADER_BYTES) : 0;
        size -= size % 2;
        nil_meta_t meta;
        nil_store_meta_read(id, &meta);
        out[count].id = id;
        out[count].data_bytes = size;
        out[count].epoch = meta.epoch;
        out[count].state = meta.state;
        memcpy(out[count].title, meta.title, sizeof(out[count].title));
        count++;
    }
    closedir(dir);
    qsort(out, (size_t)count, sizeof(out[0]), newest_first);
    return count;
}

uint16_t nil_store_next_id(void) {
    uint16_t last = 0;
    DIR *dir = s_ready ? opendir(BASE_PATH) : NULL;
    if (dir) {
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            uint16_t id = parse_id(ent->d_name);
            if (id > last) last = id;
        }
        closedir(dir);
    }
    uint16_t next = (uint16_t)(last + 1);
    if (next > 9999) next = 1;
    return next;
}

esp_err_t nil_store_delete(uint16_t id) {
    char path[32];
    nil_store_path(id, path, sizeof(path));
    if (unlink(path) != 0) return ESP_FAIL;
    static const char *const SIDECARS[] = { "INF", "SUM", "TXT", "DOC" };   // DOC: older firmware
    for (size_t i = 0; i < sizeof(SIDECARS) / sizeof(SIDECARS[0]); i++) {
        nil_store_side_path(id, SIDECARS[i], path, sizeof(path));
        unlink(path);
    }
    return ESP_OK;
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
    FILE *f = fopen(path, "wb");
    if (!f) return ESP_FAIL;
    bool ok = fwrite(raw, 1, sizeof(raw), f) == sizeof(raw);
    ok = fclose(f) == 0 && ok;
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
