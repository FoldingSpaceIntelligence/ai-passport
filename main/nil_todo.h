#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define NIL_TODO_AGE_S (3U * 24U * 60U * 60U)
#define NIL_TODO_ROWS 4
#define NIL_TODO_TEXT_BYTES 256

typedef struct {
    uint32_t line;
    uint16_t clip_id;
    bool checked;
    char text[NIL_TODO_TEXT_BYTES];
} nil_todo_t;

typedef struct {
    nil_todo_t rows[NIL_TODO_ROWS];
    uint32_t expires_at;
    uint16_t first;
    uint16_t count;
} nil_todo_page_t;

typedef enum {
    NIL_TODO_UNLABELED = 0,
    NIL_TODO_ACTION_SECTION,
    NIL_TODO_OTHER_SECTION,
} nil_todo_section_t;

bool nil_todo_recent(uint32_t epoch, uint32_t now);

// Return the next action item and its physical line, skipping the other minutes.
// The line number stays stable across pagination and is used for check marks.
bool nil_todo_next(FILE *minutes, uint32_t *line, nil_todo_section_t *section,
                   char text[NIL_TODO_TEXT_BYTES]);
bool nil_todo_check_read(FILE *checks, uint32_t line);
bool nil_todo_check_write(FILE *checks, uint32_t line, bool checked);
