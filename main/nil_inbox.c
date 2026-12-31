// main/nil_inbox.c - see nil_inbox.h.
#include "nil_inbox.h"
#include "nil_json.h"

#include <string.h>

static const char NOTIFICATIONS_KEY[] = "\"notifications\"";

void nil_inbox_init(nil_inbox_t *inbox) {
    if (!inbox) return;
    memset(inbox, 0, sizeof(*inbox));
}

bool nil_inbox_push(nil_inbox_t *inbox, const nil_inbox_item_t *item) {
    if (!inbox || !item || !item->id[0]) return false;
    if (inbox->count >= NIL_INBOX_MAX_ITEMS) {
        memmove(&inbox->items[0], &inbox->items[1],
                sizeof(inbox->items[0]) * (NIL_INBOX_MAX_ITEMS - 1));
        inbox->count = NIL_INBOX_MAX_ITEMS - 1;
    }
    inbox->items[inbox->count++] = *item;
    return true;
}

const nil_inbox_item_t *nil_inbox_at(const nil_inbox_t *inbox, uint16_t ui_index) {
    if (!inbox || ui_index >= inbox->count) return NULL;
    return &inbox->items[inbox->count - 1 - ui_index];
}

uint16_t nil_inbox_unread(const nil_inbox_t *inbox) {
    if (!inbox) return 0;
    uint16_t unread = 0;
    for (uint8_t i = 0; i < inbox->count; i++) {
        if (!inbox->items[i].acked) unread++;
    }
    return unread;
}

bool nil_inbox_mark_acked(nil_inbox_t *inbox, const char *id) {
    if (!inbox || !id || !id[0]) return false;
    for (uint8_t i = 0; i < inbox->count; i++) {
        if (strcmp(inbox->items[i].id, id) == 0) {
            inbox->items[i].acked = true;
            return true;
        }
    }
    return false;
}

// Remove a trailing run that was cut in the middle of a UTF-8 code point.
static void trim_utf8_tail(char *text) {
    size_t n = strlen(text);
    if (!n) return;
    size_t start = n - 1;
    while (start > 0 && (((unsigned char)text[start] & 0xC0) == 0x80)) start--;
    const unsigned char lead = (unsigned char)text[start];
    size_t need = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 :
                  (lead & 0xF8) == 0xF0 ? 4 : 1;
    if (n - start < need) text[start] = '\0';
}

typedef struct {
    char *out;
    size_t capacity;
    size_t len;
} bounded_sink_t;

static void bounded_sink(void *ctx, const char *data, size_t len) {
    bounded_sink_t *sink = ctx;
    size_t room = sink->capacity - 1 - sink->len;
    if (len > room) len = room;
    if (len) {
        memcpy(sink->out + sink->len, data, len);
        sink->len += len;
    }
    sink->out[sink->len] = '\0';
}

static void pick_text(const char *json, size_t len, const char *field,
                      char *out, size_t capacity) {
    const char *path[] = { field };
    bounded_sink_t sink = { .out = out, .capacity = capacity };
    out[0] = '\0';
    nil_json_pick_t parser;
    nil_json_pick_init(&parser, path, 1, bounded_sink, &sink);
    nil_json_pick_feed(&parser, json, len);
    trim_utf8_tail(out);
}

static bool valid_id(const char *id) {
    size_t n = strlen(id);
    if (!n || n > NIL_INBOX_ID_MAX) return false;
    for (size_t i = 0; i < n; i++) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':'))
            return false;
    }
    return true;
}

static bool parse_item(const char *json, size_t len, nil_inbox_item_t *item) {
    memset(item, 0, sizeof(*item));
    pick_text(json, len, "id", item->id, sizeof(item->id));
    if (!valid_id(item->id)) return false;
    pick_text(json, len, "title", item->title, sizeof(item->title));
    pick_text(json, len, "body", item->body, sizeof(item->body));
    pick_text(json, len, "createdAt", item->created_at, sizeof(item->created_at));
    char kind[16];
    pick_text(json, len, "kind", kind, sizeof(kind));
    if (strcmp(kind, "approval") == 0) item->kind = NIL_INBOX_KIND_APPROVAL;
    else if (strcmp(kind, "todo") == 0) item->kind = NIL_INBOX_KIND_TODO;
    else item->kind = NIL_INBOX_KIND_NOTICE;
    char acked_at[32];
    pick_text(json, len, "ackedAt", acked_at, sizeof(acked_at));
    item->acked = acked_at[0] != '\0';
    return true;
}

void nil_inbox_reader_init(nil_inbox_reader_t *reader, nil_inbox_t *out) {
    if (!reader) return;
    memset(reader, 0, sizeof(*reader));
    reader->out = out;
    reader->state = NIL_INBOX_READER_SEARCH;
}

static bool fail(nil_inbox_reader_t *reader) {
    reader->state = NIL_INBOX_READER_FAILED;
    return false;
}

static bool append_object(nil_inbox_reader_t *reader, char c) {
    if ((size_t)reader->obj_len + 1 >= sizeof(reader->obj)) return fail(reader);
    reader->obj[reader->obj_len++] = c;
    return true;
}

bool nil_inbox_reader_feed(nil_inbox_reader_t *reader, const char *data, size_t len) {
    if (!reader || !data || reader->state == NIL_INBOX_READER_FAILED) return false;
    for (size_t i = 0; i < len; i++) {
        const char c = data[i];
        if (reader->state == NIL_INBOX_READER_DONE) return true;
        if (reader->state == NIL_INBOX_READER_SEARCH) {
            if (c == NOTIFICATIONS_KEY[reader->match]) {
                reader->match++;
                if (reader->match == (uint8_t)(sizeof(NOTIFICATIONS_KEY) - 1)) {
                    reader->state = NIL_INBOX_READER_COLON;
                    reader->match = 0;
                }
            } else {
                reader->match = (c == '"') ? 1 : 0;
            }
            continue;
        }
        if (reader->state == NIL_INBOX_READER_COLON) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
            if (c == ':') { reader->state = NIL_INBOX_READER_VALUE; continue; }
            // The token was a string value, not the top-level key.
            reader->state = NIL_INBOX_READER_SEARCH;
            reader->match = (c == '"') ? 1 : 0;
            continue;
        }
        if (reader->state == NIL_INBOX_READER_VALUE) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
            if (c == '[') { reader->state = NIL_INBOX_READER_ITEM; continue; }
            return fail(reader);
        }
        if (reader->state == NIL_INBOX_READER_ITEM) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',') continue;
            if (c == ']') { reader->state = NIL_INBOX_READER_DONE; return true; }
            if (c != '{') return fail(reader);
            reader->obj_len = 0;
            reader->depth = 1;
            reader->in_string = false;
            reader->escape = false;
            if (!append_object(reader, c)) return false;
            reader->state = NIL_INBOX_READER_OBJECT;
            continue;
        }
        if (reader->state == NIL_INBOX_READER_AFTER_OBJECT) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
            if (c == ',') { reader->state = NIL_INBOX_READER_ITEM; continue; }
            if (c == ']') { reader->state = NIL_INBOX_READER_DONE; return true; }
            return fail(reader);
        }
        // NIL_INBOX_READER_OBJECT
        if (!append_object(reader, c)) return false;
        if (reader->in_string) {
            if (reader->escape) reader->escape = false;
            else if (c == '\\') reader->escape = true;
            else if (c == '"') reader->in_string = false;
            continue;
        }
        if (c == '"') reader->in_string = true;
        else if (c == '{' || c == '[') reader->depth++;
        else if (c == '}' || c == ']') {
            if (reader->depth == 0) return fail(reader);
            reader->depth--;
            if (reader->depth == 0) {
                if (reader->out) {
                    nil_inbox_item_t item;
                    if (!parse_item(reader->obj, reader->obj_len, &item) ||
                        !nil_inbox_push(reader->out, &item)) return fail(reader);
                }
                reader->state = NIL_INBOX_READER_AFTER_OBJECT;
            }
        }
    }
    return reader->state != NIL_INBOX_READER_FAILED;
}

bool nil_inbox_reader_finish(const nil_inbox_reader_t *reader) {
    return reader && reader->state == NIL_INBOX_READER_DONE;
}
