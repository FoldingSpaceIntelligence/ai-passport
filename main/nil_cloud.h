// main/nil_cloud.h - upload recordings to nil-passport-backend and fetch the results.
//
// The upload queue is the INF state of each recording (nil_meta.h) on the FAT
// partition, so it survives power cuts. One worker task uploads pending
// recordings oldest first over HTTPS (server certificate checked against the
// ESP-IDF CA bundle, device token in the Authorization header), then polls the
// server until it reports the title, minutes (-> .SUM) and transcript (-> .TXT).
// New uploads start only while Wi-Fi is online and nothing is being recorded;
// network and server errors are retried with a growing delay. The device holds
// no third-party API key: the backend calls the speech and language services.
//
// The callback runs on the worker task whenever a recording's state or the
// worker's activity changes: enqueue only.
#pragma once

#include "esp_err.h"
#include "nil_inbox.h"
#include <stdbool.h>
#include <stdint.h>

typedef void (*nil_cloud_cb_t)(void);

// Call after nil_store_init(): also re-queues recordings cut off by a reset.
esp_err_t nil_cloud_init(nil_cloud_cb_t cb);

// Look for work now (a recording was saved).
void nil_cloud_kick(void);
// Recording owns the device until its WAV and metadata are saved.
void nil_cloud_set_recording(bool recording);
// The clock was set: date recordings made earlier in this boot.
void nil_cloud_time_synced(void);

// Recording being uploaded or fetched (0 when idle) and its nil_stage_t.
void nil_cloud_activity(uint16_t *id, uint8_t *stage);
// True when uploads are off until the next boot (no device token, or the server rejected it).
bool nil_cloud_blocked(void);

// Agent Context Hub inbox. The endpoint/token are written into the ignored
// nil_secrets.h by the DSH personalization builder; an empty token disables
// the feature. None of these calls log or return the bearer token.
bool nil_cloud_inbox_enabled(void);
void nil_cloud_inbox_snapshot(nil_inbox_t *out);
void nil_cloud_inbox_refresh(void);
bool nil_cloud_inbox_ack(const char *id);
