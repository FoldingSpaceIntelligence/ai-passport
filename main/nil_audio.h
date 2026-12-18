// main/nil_audio.h - recording and playback worker for Nil Passport.
//
// One audio task owns the codec and the open file; a writer task drains
// recorded PCM to Flash so that slow erases do not stall the microphone.
// Commands are synchronous and must come from a single task (the input task),
// never from a button callback. Status getters may be read from any task.
#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    NIL_AUDIO_EVENT_RECORD_STOPPED = 1,  // recording ended by itself (full or error)
    NIL_AUDIO_EVENT_PLAY_FINISHED,       // playback reached the end or failed
} nil_audio_event_t;

typedef void (*nil_audio_event_cb_t)(nil_audio_event_t event);

esp_err_t nil_audio_init(nil_audio_event_cb_t cb);

// Start a new recording and report its clip id on success. ESP_ERR_NO_MEM when the storage is full,
// ESP_ERR_INVALID_STATE when storage or the codec is unavailable.
esp_err_t nil_audio_record_start(uint16_t *id);
// Stop and save the recording.
esp_err_t nil_audio_record_stop(void);

// Choose the clip that play/seek act on (0 clears it); position starts at 0.
void nil_audio_select(uint16_t id, uint32_t data_bytes);
// Play the selected clip from the current position (from 0 when at the end).
esp_err_t nil_audio_play(void);
void nil_audio_pause(void);
void nil_audio_seek(int32_t delta_s);
// Stop playback or recording and clear the selection.
void nil_audio_stop(void);

bool nil_audio_is_recording(void);
bool nil_audio_is_playing(void);
uint32_t nil_audio_pos_bytes(void);
uint32_t nil_audio_rec_bytes(void);
// Last error behind an event, cleared when read (ESP_OK when none).
esp_err_t nil_audio_take_error(void);
