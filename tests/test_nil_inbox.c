// Host tests for main/nil_inbox.c: bounded model and streaming Hub response.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_inbox.h"

static bool feed(nil_inbox_t *inbox, nil_inbox_reader_t *reader, const char *doc, size_t step) {
    nil_inbox_init(inbox);
    nil_inbox_reader_init(reader, inbox);
    size_t len = strlen(doc);
    for (size_t i = 0; i < len; i += step) {
        size_t n = len - i < step ? len - i : step;
        if (!nil_inbox_reader_feed(reader, doc + i, n)) return false;
    }
    return nil_inbox_reader_finish(reader);
}

static void test_hub_response(void) {
    const char *doc =
        "{\"ok\":true,\"deviceId\":\"dev_test\",\"notifications\":["
        "{\"id\":\"ntf_1111111111111111\",\"kind\":\"todo\",\"title\":\"Update the release notes\","
        "\"body\":\"A small task from the agent.\",\"status\":\"queued\",\"createdAt\":\"2026-12-21T03:00:00.000Z\","
        "\"ackedAt\":null,\"deliveries\":[{\"channel\":\"passport\",\"status\":\"queued\",\"ackedAt\":null}]},"
        "{\"id\":\"ntf_2222222222222222\",\"kind\":\"approval\",\"title\":\"批准发布预算\","
        "\"body\":\"请确认周五演示预算。\",\"status\":\"delivered\",\"createdAt\":\"2026-12-21T04:00:00.000Z\","
        "\"ackedAt\":\"2026-12-21T04:01:00.000Z\",\"deliveries\":[{\"channel\":\"passport\",\"status\":\"delivered\",\"ackedAt\":\"2026-12-21T04:01:00.000Z\"}]}"
        "]}";
    for (size_t step = 1; step <= 23; step++) {
        nil_inbox_t inbox;
        nil_inbox_reader_t reader;
        assert(feed(&inbox, &reader, doc, step));
        assert(inbox.count == 2);
        const nil_inbox_item_t *newest = nil_inbox_at(&inbox, 0);
        const nil_inbox_item_t *older = nil_inbox_at(&inbox, 1);
        assert(newest && older);
        assert(strcmp(newest->id, "ntf_2222222222222222") == 0);
        assert(newest->kind == NIL_INBOX_KIND_APPROVAL);
        assert(strcmp(newest->title, "批准发布预算") == 0);
        assert(strcmp(newest->body, "请确认周五演示预算。") == 0);
        assert(newest->acked);
        assert(strcmp(older->id, "ntf_1111111111111111") == 0);
        assert(older->kind == NIL_INBOX_KIND_TODO);
        assert(!older->acked);
        assert(nil_inbox_unread(&inbox) == 1);
        assert(nil_inbox_at(&inbox, 2) == NULL);
        assert(nil_inbox_mark_acked(&inbox, "ntf_1111111111111111"));
        assert(nil_inbox_unread(&inbox) == 0);
        assert(!nil_inbox_mark_acked(&inbox, "ntf_missing"));
    }
}

static void test_keeps_newest_eight(void) {
    char doc[16384];
    size_t used = (size_t)snprintf(doc, sizeof(doc), "{\"ok\":true,\"notifications\":[");
    for (int i = 1; i <= 12; i++) {
        used += (size_t)snprintf(doc + used, sizeof(doc) - used,
            "%s{\"id\":\"ntf_%016x\",\"kind\":\"approval\",\"title\":\"Item %d\",\"body\":\"Body %d\","
            "\"createdAt\":\"2026-12-21T04:00:00.000Z\",\"ackedAt\":null}",
            i == 1 ? "" : ",", (unsigned)i, i, i);
        assert(used < sizeof(doc));
    }
    snprintf(doc + used, sizeof(doc) - used, "]}");
    nil_inbox_t inbox;
    nil_inbox_reader_t reader;
    assert(feed(&inbox, &reader, doc, 7));
    assert(inbox.count == NIL_INBOX_MAX_ITEMS);
    assert(strcmp(inbox.items[0].id, "ntf_0000000000000005") == 0);
    assert(strcmp(nil_inbox_at(&inbox, 0)->id, "ntf_000000000000000c") == 0);
    assert(strcmp(nil_inbox_at(&inbox, 7)->id, "ntf_0000000000000005") == 0);
    assert(nil_inbox_unread(&inbox) == NIL_INBOX_MAX_ITEMS);
}

static void test_string_value_named_notifications_is_not_the_key(void) {
    const char *doc =
        "{\"note\":\"notifications\",\"notifications\":["
        "{\"id\":\"ntf_aaaaaaaaaaaaaaaa\",\"kind\":\"approval\",\"title\":\"T\",\"body\":\"B\","
        "\"createdAt\":\"2026-12-21T04:00:00.000Z\",\"ackedAt\":null}]}";
    nil_inbox_t inbox;
    nil_inbox_reader_t reader;
    assert(feed(&inbox, &reader, doc, 3));
    assert(inbox.count == 1);
    assert(strcmp(inbox.items[0].id, "ntf_aaaaaaaaaaaaaaaa") == 0);
}

static void test_utf8_truncation_leaves_valid_boundary(void) {
    char doc[4096];
    size_t used = (size_t)snprintf(doc, sizeof(doc), "{\"notifications\":[{\"id\":\"ntf_bbbbbbbbbbbbbbbb\","
        "\"kind\":\"notice\",\"title\":\"");
    for (int i = 0; i < 40; i++) {
        used += (size_t)snprintf(doc + used, sizeof(doc) - used, "审");
    }
    used += (size_t)snprintf(doc + used, sizeof(doc) - used, "\",\"body\":\"");
    for (int i = 0; i < 140; i++) {
        used += (size_t)snprintf(doc + used, sizeof(doc) - used, "审");
    }
    snprintf(doc + used, sizeof(doc) - used, "\",\"createdAt\":\"x\",\"ackedAt\":null}]}");
    nil_inbox_t inbox;
    nil_inbox_reader_t reader;
    assert(feed(&inbox, &reader, doc, 5));
    assert(inbox.count == 1);
    assert(strlen(inbox.items[0].title) == NIL_INBOX_TITLE_MAX);
    size_t body_len = strlen(inbox.items[0].body);
    assert(body_len <= NIL_INBOX_BODY_MAX && body_len >= NIL_INBOX_BODY_MAX - 2);
    assert(body_len % 3 == 0);   // the cut was moved back off a partial 3-byte character
}

static void test_truncated_response_is_rejected(void) {
    const char *doc = "{\"notifications\":[{\"id\":\"ntf_cccccccccccccccc\","
        "\"kind\":\"approval\",\"title\":\"x\",\"body\":\"y\"}";
    nil_inbox_t inbox;
    nil_inbox_reader_t reader;
    assert(!feed(&inbox, &reader, doc, 4));
}

int main(void) {
    test_hub_response();
    test_keeps_newest_eight();
    test_string_value_named_notifications_is_not_the_key();
    test_utf8_truncation_leaves_valid_boundary();
    test_truncated_response_is_rejected();
    puts("nil inbox tests: PASS");
    return 0;
}
