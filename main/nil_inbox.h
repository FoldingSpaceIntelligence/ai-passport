// main/nil_inbox.h - bounded Agent Context inbox model and streaming parser.
//
// The Hub response is a JSON array of ordinary notification objects. The full
// response can contain hundreds of entries, while this no-PSRAM badge only keeps
// the newest few. The streaming reader finds "notifications", buffers one object
// at a time, decodes its displayed fields with nil_json and retains the newest
// NIL_INBOX_MAX_ITEMS in oldest-to-newest storage order. No heap is retained.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_INBOX_MAX_ITEMS 8
#define NIL_INBOX_ID_MAX 32
#define NIL_INBOX_TITLE_MAX 96
#define NIL_INBOX_BODY_MAX 320
#define NIL_INBOX_TIME_MAX 24
#define NIL_INBOX_OBJECT_MAX 6144

typedef enum {
    NIL_INBOX_KIND_NOTICE = 0,
    NIL_INBOX_KIND_APPROVAL,
    NIL_INBOX_KIND_TODO,
} nil_inbox_kind_t;

typedef struct {
    char id[NIL_INBOX_ID_MAX + 1];
    char title[NIL_INBOX_TITLE_MAX + 1];
    char body[NIL_INBOX_BODY_MAX + 1];
    char created_at[NIL_INBOX_TIME_MAX + 1];
    uint8_t kind;
    bool acked;
} nil_inbox_item_t;

typedef struct {
    nil_inbox_item_t items[NIL_INBOX_MAX_ITEMS];   // oldest -> newest
    uint8_t count;
} nil_inbox_t;

void nil_inbox_init(nil_inbox_t *inbox);

// Keep the newest N items. Returns true when the item was accepted.
bool nil_inbox_push(nil_inbox_t *inbox, const nil_inbox_item_t *item);

// UI index 0 is the newest item; valid only below inbox->count.
const nil_inbox_item_t *nil_inbox_at(const nil_inbox_t *inbox, uint16_t ui_index);
uint16_t nil_inbox_unread(const nil_inbox_t *inbox);

// Record the ACK that the server accepted. Returns true if the id was found.
bool nil_inbox_mark_acked(nil_inbox_t *inbox, const char *id);

typedef enum {
    NIL_INBOX_READER_SEARCH = 0,
    NIL_INBOX_READER_COLON,
    NIL_INBOX_READER_VALUE,
    NIL_INBOX_READER_ITEM,
    NIL_INBOX_READER_OBJECT,
    NIL_INBOX_READER_AFTER_OBJECT,
    NIL_INBOX_READER_DONE,
    NIL_INBOX_READER_FAILED,
} nil_inbox_reader_state_t;

typedef struct {
    nil_inbox_t *out;
    uint8_t state;
    uint8_t match;
    uint16_t depth;
    uint16_t obj_len;
    bool in_string;
    bool escape;
    char obj[NIL_INBOX_OBJECT_MAX];
} nil_inbox_reader_t;

// Pure streaming parser. Feed arbitrary HTTP chunk sizes, then call finish().
// finish() is true only after a complete notifications array was consumed.
void nil_inbox_reader_init(nil_inbox_reader_t *reader, nil_inbox_t *out);
bool nil_inbox_reader_feed(nil_inbox_reader_t *reader, const char *data, size_t len);
bool nil_inbox_reader_finish(const nil_inbox_reader_t *reader);
