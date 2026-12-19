// main/nil_reader.c - see nil_reader.h.
#include "nil_reader.h"
#include "nil_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WINDOW_BYTES 1024
#define MAX_PAGES    512

static size_t read_window(FILE *f, uint32_t offset, char *buf, bool *at_end) {
    if (fseek(f, (long)offset, SEEK_SET) != 0) return 0;
    size_t n = fread(buf, 1, WINDOW_BYTES, f);
    *at_end = n < WINDOW_BYTES;
    return n;
}

bool nil_reader_open(nil_reader_t *r, uint16_t id, const char *ext, int max_width, int max_lines,
                     nil_text_width_t width, void *ctx) {
    memset(r, 0, sizeof(*r));
    char path[32];
    nil_store_side_path(id, ext, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char *buf = malloc(WINDOW_BYTES);
    char *page = malloc(NIL_READER_PAGE_BYTES);
    r->starts = malloc(sizeof(uint32_t) * MAX_PAGES);
    bool ok = buf && page && r->starts;
    uint32_t offset = 0;
    while (ok && r->pages < MAX_PAGES) {
        bool at_end;
        size_t n = read_window(f, offset, buf, &at_end);
        if (n == 0) break;
        size_t used = nil_text_page(buf, n, at_end, max_width, max_lines, width, ctx, page,
                                    NIL_READER_PAGE_BYTES);
        r->starts[r->pages++] = offset;
        offset += (uint32_t)used;
    }
    fclose(f);
    free(buf);
    free(page);
    if (!ok || r->pages == 0) {
        nil_reader_close(r);
        return false;
    }
    r->id = id;
    strlcpy(r->ext, ext, sizeof(r->ext));
    r->max_width = max_width;
    r->max_lines = max_lines;
    r->width = width;
    r->ctx = ctx;
    return true;
}

void nil_reader_close(nil_reader_t *r) {
    free(r->starts);
    memset(r, 0, sizeof(*r));
}

bool nil_reader_render(const nil_reader_t *r, char *out, size_t size) {
    out[0] = '\0';
    if (!r->starts || r->page >= r->pages) return false;
    char path[32];
    nil_store_side_path(r->id, r->ext, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    char *buf = malloc(WINDOW_BYTES);
    bool ok = f && buf;
    if (ok) {
        bool at_end;
        size_t n = read_window(f, r->starts[r->page], buf, &at_end);
        nil_text_page(buf, n, at_end, r->max_width, r->max_lines, r->width, r->ctx, out, size);
    }
    if (f) fclose(f);
    free(buf);
    return ok;
}
