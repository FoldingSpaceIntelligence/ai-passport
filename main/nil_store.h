// main/nil_store.h - recordings stored as WAV files on the FAT "storage" partition.
//
// Files are /rec/R0001.WAV, R0002.WAV, ... (8 kHz, 16-bit, mono). Call from
// worker tasks only: these functions do file-system I/O.
#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_STORE_MAX_CLIPS 64
#define NIL_STORE_SAMPLE_RATE 8000
#define NIL_STORE_BYTES_PER_SEC (NIL_STORE_SAMPLE_RATE * 2)

typedef struct {
    uint16_t id;          // number in the file name, also shown as the title
    uint32_t data_bytes;  // PCM bytes after the WAV header
} nil_clip_t;

// Mount the partition, formatting it if it has never been used.
esp_err_t nil_store_init(void);
bool nil_store_ready(void);

// List recordings, newest first. Returns the number written to `out`.
int nil_store_scan(nil_clip_t *out, int max);

// Next unused id (one more than the largest id on disk).
uint16_t nil_store_next_id(void);

void nil_store_path(uint16_t id, char *buf, size_t len);
esp_err_t nil_store_delete(uint16_t id);
uint64_t nil_store_free_bytes(void);
