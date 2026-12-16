// main/nil_meta.h - per-recording metadata and list-row text (pure logic, host-tested).
//
// Each recording R0001.WAV has a 56-byte sidecar R0001.INF with its start time,
// processing state and generated title. The transcript (R0001.TXT) and the
// minutes plus transcript shown by the reader (R0001.DOC) are separate files.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define NIL_META_BYTES     56
#define NIL_META_TITLE_MAX 36     // bytes including the NUL: 11 Chinese characters

typedef enum {
    NIL_META_RECORDING = 0,   // being written (or cut off by a reset)
    NIL_META_PENDING,         // saved, waiting for transcription
    NIL_META_TRANSCRIBED,     // transcript saved, waiting for the minutes
    NIL_META_DONE,            // title and minutes saved (or no speech found)
} nil_meta_state_t;

typedef enum {
    NIL_STAGE_IDLE = 0,
    NIL_STAGE_TRANSCRIBE,
    NIL_STAGE_SUMMARIZE,
} nil_stage_t;

typedef struct {
    uint32_t epoch;        // recording start, Unix time; 0 when the clock was not set
    uint32_t boot_id;      // boot the recording started in (to date it after a late clock sync)
    uint32_t uptime_s;     // seconds since that boot when it started
    uint8_t state;         // nil_meta_state_t
    char title[NIL_META_TITLE_MAX];   // empty until generated
} nil_meta_t;

void nil_meta_encode(const nil_meta_t *m, uint8_t out[NIL_META_BYTES]);
// False when `in` is not a metadata record (wrong size or magic).
bool nil_meta_decode(const uint8_t *in, size_t len, nil_meta_t *m);

// Store a generated title: newlines and tabs become spaces, surrounding spaces
// and quotes are dropped, and the text is cut at a character boundary to fit.
void nil_meta_set_title(nil_meta_t *m, const char *src, size_t len);

// Second list row: "12月17日 14:30 · 3分25秒", or "时间未知 · 25秒" when t is NULL.
void nil_meta_format_row(char *buf, size_t len, const struct tm *t, uint32_t seconds);

// Processing status appended to the row, or NULL when nothing is pending.
//   active/stage   the cloud worker is on this recording
//   failed         the worker gave up on it until the next boot
//   configured     Wi-Fi credentials are saved; online: connected
const char *nil_meta_status(uint8_t state, bool active, uint8_t stage, bool failed,
                            bool configured, bool online);
