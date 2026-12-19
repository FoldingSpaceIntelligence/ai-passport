// main/nil_meta.h - per-recording metadata and list-row text (pure logic, host-tested).
//
// Each recording has a 56-byte R0001.INF with its start time, original duration,
// upload state and generated title. The INF states form the persistent upload
// queue: they live on the FAT partition, so work resumes after a power cut.
// The minutes (R0001.SUM) and transcript (R0001.TXT) come back from the server.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define NIL_META_BYTES     56
#define NIL_META_TITLE_MAX 36     // bytes including the NUL: 11 Chinese characters

typedef enum {
    NIL_META_RECORDING = 0,   // being written (or cut off by a reset)
    NIL_META_PENDING,         // saved, queued for upload
    NIL_META_UPLOADED,        // on the server, waiting for its title, minutes and transcript
    NIL_META_DONE,            // title, minutes and transcript saved
    NIL_META_FAILED,          // the server gave up processing it
    NIL_META_GONE,            // deleted on the server; the local copy stays
    NIL_META_DISCARDED,       // local audio was explicitly cleared before upload
    NIL_META_REJECTED,        // upload permanently refused, local audio retained
    NIL_META_STATE_COUNT,
} nil_meta_state_t;

typedef enum {
    NIL_STAGE_IDLE = 0,
    NIL_STAGE_UPLOAD,
    NIL_STAGE_FETCH,
} nil_stage_t;

typedef struct {
    uint32_t epoch;        // recording start, Unix time; 0 when the clock was not set
    uint32_t boot_id;      // boot the recording started in (to date it after a late clock sync)
    uint32_t uptime_s;     // seconds since that boot when it started
    uint8_t state;         // nil_meta_state_t
    bool audio_uploaded;  // server acknowledged these exact bytes
    uint16_t duration_s;
    char title[NIL_META_TITLE_MAX];   // empty until generated
} nil_meta_t;

void nil_meta_encode(const nil_meta_t *m, uint8_t out[NIL_META_BYTES]);
// False when `in` is not a metadata record (wrong size or magic).
bool nil_meta_decode(const uint8_t *in, size_t len, nil_meta_t *m);

// Store a generated title: newlines and tabs become spaces, surrounding spaces
// and quotes are dropped, and the text is cut at a character boundary to fit.
void nil_meta_set_title(nil_meta_t *m, const char *src, size_t len);

// Default title as YYYY-MM-DD HH:MM, with dashes for an unknown start time.
void nil_meta_format_default_title(char *buf, size_t len, const struct tm *t);

// Second list row: "12月17日 14:30 · 3分25秒", or "时间未知 · 25秒" when t is NULL.
void nil_meta_format_row(char *buf, size_t len, const struct tm *t, uint32_t seconds);

// Processing status appended to the row, or NULL when nothing is pending.
//   active/stage   the cloud worker is on this recording
//   blocked        uploads are off until the next boot (no or rejected device token)
//   configured     Wi-Fi credentials are saved; online: connected
const char *nil_meta_status(uint8_t state, bool active, uint8_t stage, bool blocked,
                            bool configured, bool online);
