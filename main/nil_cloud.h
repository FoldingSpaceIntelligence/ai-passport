// main/nil_cloud.h - background transcription and minutes for saved recordings.
//
// One worker task takes recordings oldest first. It uploads the WAV to Volcengine
// speech recognition (transcript -> .TXT), then asks an OpenAI-compatible model
// for a short title and minutes (title -> .INF, minutes plus transcript -> .DOC).
// It works only while Wi-Fi is online, nothing is being recorded and Bluetooth
// setup is closed. Failures are retried with a growing delay; a recording the
// services reject three times in a row is skipped until Wi-Fi reconnects or the
// device restarts. Keys come from main/nil_secrets.h.
//
// The callback runs on the worker task whenever a recording's state or the
// worker's activity changes: enqueue only.
#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

typedef void (*nil_cloud_cb_t)(void);

// Call after nil_store_init(): also marks recordings cut off by a reset as pending.
esp_err_t nil_cloud_init(nil_cloud_cb_t cb);

// Look for work now (a recording was saved, or the network came up).
void nil_cloud_kick(void);
// Give recordings skipped after repeated failures another chance.
void nil_cloud_retry_failed(void);
// The clock was set: date recordings made earlier in this boot.
void nil_cloud_time_synced(void);

// Recording being processed (0 when idle) and its nil_stage_t.
void nil_cloud_activity(uint16_t *id, uint8_t *stage);
bool nil_cloud_failed(uint16_t id);
