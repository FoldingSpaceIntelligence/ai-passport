// Host test for main/nil_meta.c: sidecar format, titles and list-row text.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_meta.h"

static void test_roundtrip(void) {
    nil_meta_t m = { .epoch = 1797483000, .boot_id = 0xA1B2C3D4, .uptime_s = 77,
                     .state = NIL_META_UPLOADED, .audio_uploaded = true, .duration_s = 300 };
    strcpy(m.title, "项目评审会");
    uint8_t raw[NIL_META_BYTES];
    nil_meta_encode(&m, raw);
    nil_meta_t d;
    assert(nil_meta_decode(raw, sizeof(raw), &d));
    assert(d.epoch == m.epoch && d.boot_id == m.boot_id && d.uptime_s == 77);
    assert(d.state == NIL_META_UPLOADED && strcmp(d.title, "项目评审会") == 0);
    assert(d.audio_uploaded && d.duration_s == 300);
    memset(raw + 17, 0, 3);
    assert(nil_meta_decode(raw, sizeof(raw), &d));
    assert(!d.audio_uploaded && d.duration_s == 0 && d.state == NIL_META_UPLOADED);

    assert(!nil_meta_decode(raw, sizeof(raw) - 1, &d));
    raw[0] = 'X';
    assert(!nil_meta_decode(raw, sizeof(raw), &d));
    raw[0] = 'N';
    raw[16] = 9;   // unknown state from a future version: process it again
    assert(nil_meta_decode(raw, sizeof(raw), &d) && d.state == NIL_META_PENDING);
}

static void test_title(void) {
    nil_meta_t m;
    const char *s = "  “项目\n评审会” ";
    nil_meta_set_title(&m, s, strlen(s));
    assert(strcmp(m.title, "项目 评审会") == 0);
    s = "\"Q4 roadmap\"";
    nil_meta_set_title(&m, s, strlen(s));
    assert(strcmp(m.title, "Q4 roadmap") == 0);
    // Cut at a character boundary: 11 three-byte characters fit in 35 bytes.
    s = "一二三四五六七八九十甲乙丙";
    nil_meta_set_title(&m, s, strlen(s));
    assert(strcmp(m.title, "一二三四五六七八九十甲") == 0);
    nil_meta_set_title(&m, "", 0);
    assert(m.title[0] == '\0');
}

static void test_default_title(void) {
    char buf[17];
    struct tm t = { .tm_year = 126, .tm_mon = 0, .tm_mday = 7, .tm_hour = 9, .tm_min = 5 };
    nil_meta_format_default_title(buf, sizeof(buf), &t);
    assert(strcmp(buf, "2026-01-07 09:05") == 0);
    nil_meta_format_default_title(buf, sizeof(buf), NULL);
    assert(strcmp(buf, "---------- --:--") == 0);
}

static void test_row(void) {
    char buf[64];
    struct tm t = { .tm_mon = 11, .tm_mday = 7, .tm_hour = 9, .tm_min = 5 };
    nil_meta_format_row(buf, sizeof(buf), &t, 205);
    assert(strcmp(buf, "12月7日 09:05 · 3分25秒") == 0);
    nil_meta_format_row(buf, sizeof(buf), NULL, 25);
    assert(strcmp(buf, "时间未知 · 25秒") == 0);
    nil_meta_format_row(buf, sizeof(buf), &t, 3725);
    assert(strcmp(buf, "12月7日 09:05 · 1时02分") == 0);
}

static void test_status(void) {
    assert(nil_meta_status(NIL_META_DONE, false, 0, false, true, true) == NULL);
    assert(strcmp(nil_meta_status(NIL_META_PENDING, true, NIL_STAGE_UPLOAD, false, true, true),
                  "上传中") == 0);
    assert(strcmp(nil_meta_status(NIL_META_UPLOADED, true, NIL_STAGE_FETCH, false, true, true),
                  "取回结果") == 0);
    assert(strcmp(nil_meta_status(NIL_META_UPLOADED, false, 0, false, true, false), "云端处理中") == 0);
    assert(strcmp(nil_meta_status(NIL_META_FAILED, false, 0, false, true, true), "处理失败") == 0);
    assert(strcmp(nil_meta_status(NIL_META_GONE, false, 0, false, true, true), "云端已删除") == 0);
    assert(strcmp(nil_meta_status(NIL_META_PENDING, false, 0, true, true, true), "无法上传") == 0);
    assert(strcmp(nil_meta_status(NIL_META_PENDING, false, 0, false, false, false), "待配网") == 0);
    assert(strcmp(nil_meta_status(NIL_META_PENDING, false, 0, false, true, false), "待联网") == 0);
    assert(strcmp(nil_meta_status(NIL_META_PENDING, false, 0, false, true, true), "等待上传") == 0);
}

int main(void) {
    test_roundtrip();
    test_title();
    test_default_title();
    test_row();
    test_status();
    puts("test_nil_meta: PASS");
    return 0;
}
