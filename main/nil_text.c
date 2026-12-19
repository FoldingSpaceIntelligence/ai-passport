// main/nil_text.c - see nil_text.h.
#include "nil_text.h"

#include <string.h>

size_t nil_utf8_decode(const char *s, size_t len, uint32_t *cp) {
    const unsigned char *u = (const unsigned char *)s;
    if (len == 0) return 0;
    unsigned char c = u[0];
    size_t n;
    uint32_t v;
    if (c < 0x80) {
        *cp = c;
        return 1;
    } else if ((c & 0xE0) == 0xC0) {
        n = 2;
        v = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        n = 3;
        v = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
        n = 4;
        v = c & 0x07;
    } else {
        *cp = 0xFFFD;
        return 1;
    }
    for (size_t i = 1; i < n; i++) {
        if (i >= len) return 0;
        if ((u[i] & 0xC0) != 0x80) {
            *cp = 0xFFFD;
            return 1;
        }
        v = (v << 6) | (u[i] & 0x3F);
    }
    *cp = v;
    return n;
}

size_t nil_text_page(const char *text, size_t len, bool at_end, int max_width, int max_lines,
                     nil_text_width_t width, void *ctx, char *out, size_t out_size) {
    static const char REPLACEMENT[3] = { (char)0xEF, (char)0xBF, (char)0xBD };
    size_t i = 0, w = 0;
    int line = 0, x = 0;
    if (out_size == 0) return 0;
    while (i < len && max_lines > 0) {
        uint32_t cp;
        size_t n = nil_utf8_decode(text + i, len - i, &cp);
        bool bad = cp == 0xFFFD && n == 1;
        if (n == 0) {
            if (!at_end) break;
            n = len - i;
            cp = 0xFFFD;
            bad = true;
        }
        if (cp == '\r') {
            i += n;
            continue;
        }
        if (cp == '\n') {
            i += n;
            if (line + 1 >= max_lines) break;
            if (w + 1 >= out_size) break;
            out[w++] = '\n';
            line++;
            x = 0;
            continue;
        }
        int cw = width(ctx, cp);
        if (x > 0 && x + cw > max_width) {
            if (line + 1 >= max_lines || w + 1 >= out_size) break;
            out[w++] = '\n';
            line++;
            x = 0;
        }
        const char *src = bad ? REPLACEMENT : text + i;
        size_t bytes = bad ? sizeof(REPLACEMENT) : n;
        if (w + bytes >= out_size) break;
        memcpy(out + w, src, bytes);
        w += bytes;
        x += cw;
        i += n;
    }
    out[w] = '\0';
    if (i == 0 && len > 0) {
        // Nothing fits (a tiny buffer or no lines): skip one character so callers progress.
        uint32_t cp;
        size_t n = nil_utf8_decode(text, len, &cp);
        i = n ? n : len;
    }
    return i;
}
