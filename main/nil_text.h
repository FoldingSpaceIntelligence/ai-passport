// main/nil_text.h - break UTF-8 text into screen pages (pure logic, host-tested).
//
// The reader pages through transcripts far longer than RAM-friendly LVGL labels,
// so it lays out one page at a time from a file window: characters fill a line
// up to max_width pixels (any character may end a line, as Chinese text allows),
// '\n' starts a new line, and a page holds max_lines lines.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Advance width in pixels of code point `cp`.
typedef int (*nil_text_width_t)(void *ctx, uint32_t cp);

// Lay out the page that starts at `text` (len bytes available; at_end is true
// when no text follows them). Writes the page to `out` with '\n' between lines,
// NUL-terminated within out_size, and returns the number of bytes of `text` it
// covers (0 only when len is 0). A newline right after a full page is consumed
// so that the next page does not start with an empty line.
size_t nil_text_page(const char *text, size_t len, bool at_end, int max_width, int max_lines,
                     nil_text_width_t width, void *ctx, char *out, size_t out_size);

// Decode one UTF-8 character. Returns its length, 0 when the sequence is cut
// off by the end of the buffer, or 1 with *cp = U+FFFD for an invalid byte.
size_t nil_utf8_decode(const char *s, size_t len, uint32_t *cp);
