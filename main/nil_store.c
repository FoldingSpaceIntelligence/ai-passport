// main/nil_store.c - see nil_store.h.
#include "nil_store.h"
#include "nil_wav.h"

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BASE_PATH "/rec"
#define PARTITION_LABEL "storage"

static const char *TAG = "nil_store";
static wl_handle_t s_wl = WL_INVALID_HANDLE;
static bool s_ready;

esp_err_t nil_store_init(void) {
    if (s_ready) return ESP_OK;
    const esp_vfs_fat_mount_config_t cfg = {
        .format_if_mount_failed = true,
        .max_files = 3,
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
    snprintf(buf, len, BASE_PATH "/R%04u.WAV", (unsigned)id);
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
        out[count].id = id;
        out[count].data_bytes = size;
        count++;
    }
    closedir(dir);
    qsort(out, (size_t)count, sizeof(out[0]), newest_first);
    return count;
}

uint16_t nil_store_next_id(void) {
    nil_clip_t *clips = malloc(sizeof(nil_clip_t) * NIL_STORE_MAX_CLIPS);
    if (!clips) return 1;
    int n = nil_store_scan(clips, NIL_STORE_MAX_CLIPS);
    uint16_t next = n > 0 ? (uint16_t)(clips[0].id + 1) : 1;
    free(clips);
    if (next == 0 || next > 9999) next = 1;
    return next;
}

esp_err_t nil_store_delete(uint16_t id) {
    char path[32];
    nil_store_path(id, path, sizeof(path));
    return unlink(path) == 0 ? ESP_OK : ESP_FAIL;
}

uint64_t nil_store_free_bytes(void) {
    if (!s_ready) return 0;
    uint64_t total = 0, free_bytes = 0;
    if (esp_vfs_fat_info(BASE_PATH, &total, &free_bytes) != ESP_OK) return 0;
    return free_bytes;
}
