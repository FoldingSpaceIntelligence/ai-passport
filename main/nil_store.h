// main/nil_store.h - recordings stored as WAV files on the FAT "storage" partition.
//
// Files are /rec/R0001.WAV, R0002.WAV, ... (8 kHz, 16-bit, mono), each with
// optional sidecars of the same number: .INF metadata (nil_meta.h), .TXT
// transcript and .DOC minutes plus transcript. Call from worker tasks only:
// these functions do file-system I/O.
#pragma once

#include "esp_err.h"
#include "nil_meta.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_STORE_MAX_CLIPS 64
#define NIL_STORE_SAMPLE_RATE 8000
#define NIL_STORE_BYTES_PER_SEC (NIL_STORE_SAMPLE_RATE * 2)

typedef struct {
    uint16_t id;          // number in the file name, shown as "录音 NN" until titled
    uint32_t data_bytes;  // PCM bytes after the WAV header
    uint32_t epoch;       // recording start (Unix time), 0 when unknown
    uint8_t state;        // nil_meta_state_t
    char title[NIL_META_TITLE_MAX];
} nil_clip_t;

// Mount the partition, formatting it if it has never been used.
esp_err_t nil_store_init(void);
bool nil_store_ready(void);

// List recordings with their metadata, newest first. Returns the number written to `out`.
int nil_store_scan(nil_clip_t *out, int max);

// Next unused id (one more than the largest id on disk).
uint16_t nil_store_next_id(void);

void nil_store_path(uint16_t id, char *buf, size_t len);
// Sidecar path, e.g. ext "TXT" -> /rec/R0001.TXT.
void nil_store_side_path(uint16_t id, const char *ext, char *buf, size_t len);
// Delete the recording and its sidecars.
esp_err_t nil_store_delete(uint16_t id);
uint64_t nil_store_free_bytes(void);

// Metadata of a recording. A recording without a sidecar (made before this
// feature) reads as pending with an unknown time and returns ESP_ERR_NOT_FOUND.
esp_err_t nil_store_meta_read(uint16_t id, nil_meta_t *m);
esp_err_t nil_store_meta_write(uint16_t id, const nil_meta_t *m);

// Random number identifying this boot, and the wall-clock time (0 until the
// clock has been set from the network).
uint32_t nil_store_boot_id(void);
uint32_t nil_store_now(void);
