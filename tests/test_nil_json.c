// Host test for main/nil_json.c: streaming field extraction and string escaping.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_json.h"

typedef struct {
    char buf[256];
    size_t len;
} sink_t;

static void collect(void *ctx, const char *data, size_t len) {
    sink_t *s = ctx;
    assert(s->len + len < sizeof(s->buf));
    memcpy(s->buf + s->len, data, len);
    s->len += len;
    s->buf[s->len] = '\0';
}

// Feed `doc` in pieces of `step` bytes and return the result.
static nil_json_result_t pick(const char *doc, const char *const *path, int n, size_t step,
                              sink_t *out) {
    nil_json_pick_t p;
    memset(out, 0, sizeof(*out));
    nil_json_pick_init(&p, path, n, collect, out);
    nil_json_result_t r = NIL_JSON_RUNNING;
    size_t len = strlen(doc);
    for (size_t i = 0; i < len && r == NIL_JSON_RUNNING; i += step) {
        size_t k = len - i < step ? len - i : step;
        r = nil_json_pick_feed(&p, doc + i, k);
    }
    return r;
}

static void test_speech_response(void) {
    // Shape of the speech service answer: the word timings follow the text.
    const char *doc =
        "{\"audio_info\":{\"duration\":5483},\"result\":{\"additions\":{\"duration\":\"5483\"},"
        "\"text\":\"明天上午10点开会。\",\"utterances\":[{\"end_time\":5280,\"text\":\"x\","
        "\"words\":[{\"confidence\":0,\"text\":\"明\"}]}]}}";
    const char *path[] = { "result", "text" };
    for (size_t step = 1; step <= 7; step++) {
        sink_t s;
        assert(pick(doc, path, 2, step, &s) == NIL_JSON_FOUND);
        assert(strcmp(s.buf, "明天上午10点开会。") == 0);
    }
    // A same-named key at another depth does not match.
    const char *other[] = { "text" };
    sink_t s;
    assert(pick(doc, other, 1, 3, &s) == NIL_JSON_END && s.len == 0);
}

static void test_chat_response(void) {
    // Reasoning text sits under another key and must not be taken.
    const char *doc =
        "{\"id\":\"x\",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\","
        "\"reasoning_content\":\"想一想\",\"content\":\"{\\\"title\\\":\\\"评审会\\\","
        "\\\"summary\\\":\\\"第一行\\\\n第二行\\\"}\"},\"finish_reason\":\"stop\"}],"
        "\"usage\":{\"total_tokens\":10, \"x\": [true, null, -1.5e3]}}";
    const char *path[] = { "choices", "message", "content" };
    sink_t s;
    assert(pick(doc, path, 3, 5, &s) == NIL_JSON_FOUND);
    assert(strcmp(s.buf, "{\"title\":\"评审会\",\"summary\":\"第一行\\n第二行\"}") == 0);

    // The content is itself JSON: pick its fields.
    char inner[256];
    strcpy(inner, s.buf);
    const char *title[] = { "title" };
    const char *summary[] = { "summary" };
    sink_t t;
    assert(pick(inner, title, 1, 64, &t) == NIL_JSON_FOUND && strcmp(t.buf, "评审会") == 0);
    assert(pick(inner, summary, 1, 2, &t) == NIL_JSON_FOUND && strcmp(t.buf, "第一行\n第二行") == 0);
}

static void test_escapes_and_errors(void) {
    const char *path[] = { "a" };
    sink_t s;
    // \u escapes, including a surrogate pair (U+1F600) and a lone surrogate.
    assert(pick("{\"a\":\"\\u4e2d\\u6587 \\ud83d\\ude00 \\ud800x \\\"\\/\\t\"}", path, 1, 1, &s) ==
           NIL_JSON_FOUND);
    assert(strcmp(s.buf, "中文 \xF0\x9F\x98\x80 \xEF\xBF\xBDx \"/\t") == 0);
    // Values before the match of every kind are skipped.
    assert(pick(" { \"b\" : [1, {\"a\":\"no\"}, \"s\"], \"c\":{}, \"d\":[], \"a\" : \"yes\" } ", path,
                1, 4, &s) == NIL_JSON_FOUND);
    assert(strcmp(s.buf, "yes") == 0);
    // Arrays on the path are transparent: the first match wins.
    const char *arr[] = { "list", "a" };
    assert(pick("{\"list\":[{\"z\":1},{\"a\":\"first\"},{\"a\":\"second\"}]}", arr, 2, 3, &s) ==
           NIL_JSON_FOUND);
    assert(strcmp(s.buf, "first") == 0);
    // A non-string value at the path is not reported.
    assert(pick("{\"a\":{\"x\":1}}", path, 1, 1, &s) == NIL_JSON_END);
    // Malformed documents.
    assert(pick("{\"a\" \"x\"}", path, 1, 1, &s) == NIL_JSON_ERROR);
    assert(pick("{\"b\":1]", path, 1, 1, &s) == NIL_JSON_ERROR);
    assert(pick("<html>", path, 1, 1, &s) == NIL_JSON_ERROR);
    assert(pick("[[[[[[[[[[[[[[1]]]]]]]]]]]]]]", path, 1, 1, &s) == NIL_JSON_ERROR);
}

static void test_escape_out(void) {
    const char *in = "a\"b\\c\nd\x01中";
    size_t n = strlen(in);
    char out[64];
    size_t len = nil_json_escaped_len(in, n);
    assert(len == nil_json_escape(in, n, out));
    out[len] = '\0';
    assert(strcmp(out, "a\\\"b\\\\c\\nd\\u0001中") == 0);
    // Chunked escaping gives the same bytes.
    char two[64];
    size_t a = nil_json_escape(in, 4, two);
    size_t b = nil_json_escape(in + 4, n - 4, two + a);
    assert(a + b == len && memcmp(out, two, len) == 0);
}

int main(void) {
    test_speech_response();
    test_chat_response();
    test_escapes_and_errors();
    test_escape_out();
    puts("test_nil_json: PASS");
    return 0;
}
