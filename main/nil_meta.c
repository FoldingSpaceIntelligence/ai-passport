// main/nil_meta.c - see nil_meta.h.
#include "nil_meta.h"
#include "nil_text.h"

#include <stdio.h>
#include <string.h>

static const uint8_t MAGIC[4] = { 'N', 'I', 'M', '1' };

static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void nil_meta_encode(const nil_meta_t *m, uint8_t out[NIL_META_BYTES]) {
    memset(out, 0, NIL_META_BYTES);
    memcpy(out, MAGIC, sizeof(MAGIC));
    put_u32(out + 4, m->epoch);
    put_u32(out + 8, m->boot_id);
    put_u32(out + 12, m->uptime_s);
    out[16] = m->state;
    out[17] = m->audio_uploaded;
    out[18] = (uint8_t)m->duration_s;
    out[19] = (uint8_t)(m->duration_s >> 8);
    memcpy(out + 20, m->title, NIL_META_TITLE_MAX);
    out[20 + NIL_META_TITLE_MAX - 1] = '\0';
}

bool nil_meta_decode(const uint8_t *in, size_t len, nil_meta_t *m) {
    if (len != NIL_META_BYTES || memcmp(in, MAGIC, sizeof(MAGIC)) != 0) return false;
    m->epoch = get_u32(in + 4);
    m->boot_id = get_u32(in + 8);
    m->uptime_s = get_u32(in + 12);
    m->state = in[16] < NIL_META_STATE_COUNT ? in[16] : NIL_META_PENDING;
    m->audio_uploaded = in[17] == 1;
    m->duration_s = (uint16_t)(in[18] | (uint16_t)in[19] << 8);
    memcpy(m->title, in + 20, NIL_META_TITLE_MAX);
    m->title[NIL_META_TITLE_MAX - 1] = '\0';
    return true;
}

static bool is_trim(uint32_t cp) {
    return cp == ' ' || cp == '"' || cp == '\'' || cp == 0x3000 ||
           cp == 0x201C || cp == 0x201D || cp == 0x300C || cp == 0x300D ||
           cp == 0x300A || cp == 0x300B;
}

void nil_meta_set_title(nil_meta_t *m, const char *src, size_t len) {
    char *dst = m->title;
    size_t w = 0;
    size_t last_kept = 0;   // length up to the last character that is not trimmed
    size_t i = 0;
    // Leading spaces and quotes.
    while (i < len) {
        uint32_t cp;
        size_t n = nil_utf8_decode(src + i, len - i, &cp);
        if (n == 0 || !(is_trim(cp) || cp == '\n' || cp == '\r' || cp == '\t')) break;
        i += n;
    }
    while (i < len) {
        uint32_t cp;
        size_t n = nil_utf8_decode(src + i, len - i, &cp);
        if (n == 0) break;
        if (cp == 0xFFFD && n == 1) {
            i++;
            continue;
        }
        if (w + n > NIL_META_TITLE_MAX - 1) break;
        if (cp == '\n' || cp == '\r' || cp == '\t') {
            dst[w++] = ' ';
        } else {
            memcpy(dst + w, src + i, n);
            w += n;
            if (!is_trim(cp)) last_kept = w;
        }
        i += n;
    }
    dst[last_kept] = '\0';
}

void nil_meta_format_default_title(char *buf, size_t len, const struct tm *t) {
    if (t && strftime(buf, len, "%Y-%m-%d %H:%M", t)) return;
    snprintf(buf, len, "---------- --:--");
}

void nil_meta_format_row(char *buf, size_t len, const struct tm *t, uint32_t seconds) {
    char when[32];
    char dur[24];
    if (t) {
        snprintf(when, sizeof(when), "%d月%d日 %02d:%02d", t->tm_mon + 1, t->tm_mday,
                 t->tm_hour, t->tm_min);
    } else {
        snprintf(when, sizeof(when), "时间未知");
    }
    unsigned min = (unsigned)(seconds / 60), sec = (unsigned)(seconds % 60);
    if (min >= 60) snprintf(dur, sizeof(dur), "%u时%02u分", min / 60, min % 60);
    else if (min > 0) snprintf(dur, sizeof(dur), "%u分%02u秒", min, sec);
    else snprintf(dur, sizeof(dur), "%u秒", sec);
    snprintf(buf, len, "%s · %s", when, dur);
}

const char *nil_meta_status(uint8_t state, bool active, uint8_t stage, bool blocked,
                            bool configured, bool online) {
    if (active) return stage == NIL_STAGE_FETCH ? "取回结果" : "上传中";
    switch ((nil_meta_state_t)state) {
    case NIL_META_DONE:     return NULL;
    case NIL_META_FAILED:   return "处理失败";
    case NIL_META_REJECTED: return "处理失败";
    case NIL_META_DISCARDED: return NULL;
    case NIL_META_GONE:     return "云端已删除";
    case NIL_META_UPLOADED: return "云端处理中";
    default:                break;
    }
    if (blocked) return "无法上传";
    if (!configured) return "待配网";
    if (!online) return "待联网";
    return "等待上传";
}
