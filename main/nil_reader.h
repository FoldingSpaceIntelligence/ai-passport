// main/nil_reader.h - page through a recording's minutes and transcript (R####.DOC).
//
// Opening lays out the whole document once to know every page start, so the
// header can show "3/12" and UP can go back; pages are then read from the file
// one at a time. File I/O: call from a worker task. The width callback usually
// reads LVGL font data, so hold bsp_lvgl_lock() around open and render.
#pragma once

#include "nil_text.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIL_READER_PAGE_BYTES 768

typedef struct {
    uint16_t id;
    uint32_t *starts;      // byte offset of each page
    uint16_t pages;
    uint16_t page;         // current page
    int max_width;
    int max_lines;
    nil_text_width_t width;
    void *ctx;
} nil_reader_t;

// False when the recording has no document yet (or memory ran out).
bool nil_reader_open(nil_reader_t *r, uint16_t id, int max_width, int max_lines,
                     nil_text_width_t width, void *ctx);
void nil_reader_close(nil_reader_t *r);
// Text of the current page, NUL-terminated within `size` bytes.
bool nil_reader_render(const nil_reader_t *r, char *out, size_t size);
