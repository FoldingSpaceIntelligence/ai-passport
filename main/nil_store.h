// main/nil_store.h - audio and recording documents on the FAT "storage" partition.
//
// .WAV holds local audio until upload. .INF identifies the recording even after
// audio removal. .SUM and .TXT hold minutes and transcript. Call from worker tasks:
// these functions do file-system I/O.
#pragma once

#include "esp_err.h"
#include "nil_meta.h"
#include "nil_todo.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_STORE_MAX_CLIPS 64
#define NIL_STORE_SAMPLE_RATE 8000
#define NIL_STORE_BYTES_PER_SEC (NIL_STORE_SAMPLE_RATE * 2)

typedef struct {
    uint16_t id;          // number in the file name
    uint32_t data_bytes;  // PCM bytes after the WAV header
    uint32_t epoch;       // recording start (Unix time), 0 when unknown
    uint16_t duration_s;  // retained even after local audio removal
    uint8_t state;        // nil_meta_state_t
    char title[NIL_META_TITLE_MAX];
} nil_clip_t;

// Mount the partition, formatting it if it has never been used.
esp_err_t nil_store_init(void);
bool nil_store_ready(void);

// List recordings with their metadata, newest first. Skip `exclude_id` (0 to include all).
// Returns the number written to `out`.
int nil_store_scan(nil_clip_t *out, int max, uint16_t exclude_id);
// Like scan, but limited to IDs below `before_id` to page through older records.
int nil_store_scan_before(nil_clip_t *out, int max, uint16_t exclude_id, uint16_t before_id);

// Next unused id (one more than the largest id on disk, or 0 when full).
uint16_t nil_store_next_id(void);

void nil_store_path(uint16_t id, char *buf, size_t len);
// Sidecar path, e.g. ext "TXT" -> /rec/R0001.TXT.
void nil_store_side_path(uint16_t id, const char *ext, char *buf, size_t len);
// Delete the recording and its sidecars.
esp_err_t nil_store_delete(uint16_t id);
bool nil_store_clip_exists(uint16_t id);
uint32_t nil_store_audio_size(uint16_t id);
esp_err_t nil_store_delete_audio(uint16_t id);
FILE *nil_store_open_playback(uint16_t id);
void nil_store_close_playback(FILE *file);
bool nil_store_reclaim_audio(void);
#ifdef NIL_PURGE_EXISTING_AUDIO
esp_err_t nil_store_purge_existing_audio(void);
#endif
uint64_t nil_store_free_bytes(void);

// Metadata of a recording. A recording without a sidecar (made before this
// feature) reads as pending with an unknown time and returns ESP_ERR_NOT_FOUND.
esp_err_t nil_store_meta_read(uint16_t id, nil_meta_t *m);
esp_err_t nil_store_meta_write(uint16_t id, const nil_meta_t *m);

// Read a four-row window of actions from the recent completed minutes. Only
// the visible window's text and check marks are kept in memory.
void nil_store_todo_page(const nil_clip_t *clips, int count, uint32_t now,
                         uint16_t first, nil_todo_page_t *page);
esp_err_t nil_store_todo_check(const nil_todo_t *item, bool checked);

// Random number identifying this boot, and the wall-clock time (0 until the
// clock has been set from the network).
uint32_t nil_store_boot_id(void);
uint32_t nil_store_now(void);
