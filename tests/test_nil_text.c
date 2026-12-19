// Host test for main/nil_text.c: page layout of mixed Chinese and ASCII text.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nil_text.h"

// Unifont-like widths: 8 px for ASCII, 16 px for everything else.
static int width(void *ctx, uint32_t cp) {
    (void)ctx;
    return cp < 0x80 ? 8 : 16;
}

static size_t page(const char *text, bool at_end, int max_width, int lines, char *out, size_t size) {
    return nil_text_page(text, strlen(text), at_end, max_width, lines, width, NULL, out, size);
}

int main(void) {
    char out[128];

    // Lines wrap at the width; a full page stops before the next character.
    const char *t = "一二三四五六七";
    size_t n = page(t, true, 48, 2, out, sizeof(out));
    assert(strcmp(out, "一二三\n四五六") == 0 && n == strlen("一二三四五六"));
    n += page(t + n, true, 48, 2, out, sizeof(out));
    assert(strcmp(out, "七") == 0 && n == strlen(t));

    // ASCII is half width; '\n' starts a line, '\r' is dropped.
    n = page("ab中\r\ncdefgh", true, 32, 3, out, sizeof(out));
    assert(strcmp(out, "ab中\ncdef\ngh") == 0 && n == strlen("ab中\r\ncdefgh"));

    // A newline ending the last line is consumed with the page.
    t = "一二\n三四";
    n = page(t, true, 64, 1, out, sizeof(out));
    assert(strcmp(out, "一二") == 0 && n == strlen("一二\n"));

    // A character cut off at the end of the window waits for more text...
    t = "一二\xE4\xB8";
    n = page(t, false, 160, 4, out, sizeof(out));
    assert(strcmp(out, "一二") == 0 && n == strlen("一二"));
    // ...and becomes U+FFFD at the real end, like an invalid byte.
    n = page(t, true, 160, 4, out, sizeof(out));
    assert(strcmp(out, "一二\xEF\xBF\xBD") == 0 && n == strlen(t));
    n = page("a\xFF" "b", true, 160, 4, out, sizeof(out));
    assert(strcmp(out, "a\xEF\xBF\xBD" "b") == 0 && n == 3);

    // The output buffer limits the page; progress is still made.
    n = page("一二三", true, 160, 4, out, 7);
    assert(strcmp(out, "一二") == 0 && n == 6);
    n = page("一二三", true, 160, 4, out, 2);
    assert(out[0] == '\0' && n == 3);
    assert(page("", true, 160, 4, out, sizeof(out)) == 0 && out[0] == '\0');

    uint32_t cp;
    assert(nil_utf8_decode("\xF0\x9F\x98\x80", 4, &cp) == 4 && cp == 0x1F600);
    assert(nil_utf8_decode("\xC3", 1, &cp) == 0);
    puts("test_nil_text: PASS");
    return 0;
}
