#include "nil_todo.h"
#include "nil_text.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

bool nil_todo_recent(uint32_t epoch, uint32_t now) {
    return epoch != 0 && now >= epoch && now - epoch < NIL_TODO_AGE_S;
}

static const char *trim(const char *s) {
    for (;;) {
        if (isspace((unsigned char)*s)) s++;
        else if (strncmp(s, "　", 3) == 0) s += 3;   // glyph-check: ignore
        else return s;
    }
}

static const char *after(const char *s, const char *prefix) {
    size_t len = strlen(prefix);
    return strncasecmp(s, prefix, len) == 0 ? s + len : NULL;
}

static const char *after_bullet(const char *s) {
    if ((s[0] == '-' || s[0] == '*' || s[0] == '+') && isspace((unsigned char)s[1])) {
        return trim(s + 1);
    }
    const char *p = after(s, "•");   // glyph-check: ignore
    if (p) return trim(p);
    p = s;
    while (isdigit((unsigned char)*p)) p++;
    if (p == s) return NULL;
    if (*p == '.' || *p == ')') return trim(p + 1);
    p = after(p, "、");   // glyph-check: ignore
    return p ? trim(p) : NULL;
}

// Recognize a heading with or without brackets, and an inline label followed by a colon.
static const char *after_label(const char *s, const char *label) {
    const char *start = s;
    const char *close = NULL;
    if ((s = after(start, "【"))) close = "】";   // glyph-check: ignore
    else if ((s = after(start, "["))) close = "]";
    else s = start;
    const char *p = after(s, label);
    if (!p) return NULL;
    p = trim(p);
    if (close) {
        p = after(p, close);
        if (!p) return NULL;
        p = trim(p);
    }
    const char *colon = after(p, ":");
    if (!colon) colon = after(p, "：");   // glyph-check: ignore
    if (colon) return trim(colon);
    return !*p || close ? p : NULL;
}

static const char *action_text(char *line, nil_todo_section_t *section) {
    static const char *const actions[] = {
        "待办事项", "待办", "行动事项", "行动项", "后续行动", "后续安排", "下一步",   // glyph-check: ignore
        "action items", "action item", "next steps", "todos", "todo",
    };
    static const char *const other[] = {
        "会议纪要", "纪要", "要点", "讨论要点", "结论", "决定", "决议", "总结", "备注",   // glyph-check: ignore
        "风险", "概述", "summary", "decisions", "notes",   // glyph-check: ignore
    };
    static const char *const instructions[] = {
        "请", "安排", "跟进", "提交", "发送", "准备", "更新", "完成", "确认",   // glyph-check: ignore
    };
    static const char *const commitments[] = {
        "需在", "需要", "负责", "将于", "将在", "会在", "须在", "计划于", "计划在",   // glyph-check: ignore
        "跟进", "负责人", "截止日期", "之前完成", "前提交",   // glyph-check: ignore
    };

    const char *s = trim(line);
    const char *bullet = after_bullet(s);
    if (bullet) s = bullet;
    bool heading = *s == '#';
    while (*s == '#') s++;
    s = trim(s);
    if (after(s, "**")) {
        char *bold_end = strstr(line + (s - line) + 2, "**");
        if (bold_end) {
            memmove(bold_end, bold_end + 2, strlen(bold_end + 2) + 1);
            s = trim(s + 2);
        }
    }

    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
        const char *body = after_label(s, actions[i]);
        if (!body) continue;
        if (!*body || !bullet) *section = NIL_TODO_ACTION_SECTION;
        const char *nested = after_bullet(body);
        return nested ? nested : body;
    }
    for (size_t i = 0; i < sizeof(other) / sizeof(other[0]); i++) {
        const char *body = after_label(s, other[i]);
        if (!body) continue;
        if (!*body || heading) *section = NIL_TODO_OTHER_SECTION;
        return NULL;
    }
    if (heading) {
        *section = NIL_TODO_OTHER_SECTION;
        return NULL;
    }
    if (after(s, "[ ]") || after(s, "[x]")) return trim(s + 3);
    if (*section == NIL_TODO_ACTION_SECTION) return s;
    // Older minutes mix actions and notes in identical bullet syntax.
    if (!bullet || *section != NIL_TODO_UNLABELED) return NULL;
    for (size_t i = 0; i < sizeof(instructions) / sizeof(instructions[0]); i++) {
        if (after(s, instructions[i])) return s;
    }
    for (size_t i = 0; i < sizeof(commitments) / sizeof(commitments[0]); i++) {
        if (strstr(s, commitments[i])) return s;
    }
    return NULL;
}

bool nil_todo_next(FILE *minutes, uint32_t *line, nil_todo_section_t *section,
                   char text[NIL_TODO_TEXT_BYTES]) {
    char buf[NIL_TODO_TEXT_BYTES + 40];
    while (fgets(buf, sizeof(buf), minutes)) {
        (*line)++;
        size_t end = strcspn(buf, "\r\n");
        if (buf[end] != '\n' && !strchr(buf + end, '\n')) {
            int ch;
            while ((ch = fgetc(minutes)) != EOF && ch != '\n') {}
        }
        while (end > 0 && isspace((unsigned char)buf[end - 1])) end--;
        buf[end] = '\0';
        const char *body = action_text(buf, section);
        if (!body || !*body) continue;
        if (strcmp(body, "无") == 0 || strcmp(body, "暂无") == 0 ||
            strcmp(body, "无。") == 0 || strcmp(body, "暂无。") == 0 ||
            strcmp(body, "无待办") == 0 || strcmp(body, "暂无待办") == 0 ||
            strcasecmp(body, "none") == 0) continue;
        size_t bytes = strlen(body);
        size_t used = 0;
        while (used < bytes) {
            uint32_t cp;
            size_t n = nil_utf8_decode(body + used, bytes - used, &cp);
            if (!n || used + n >= NIL_TODO_TEXT_BYTES) break;
            used += n;
        }
        if (!used) continue;
        memcpy(text, body, used);
        text[used] = '\0';
        return true;
    }
    return false;
}

bool nil_todo_check_read(FILE *checks, uint32_t line) {
    return line && checks && fseek(checks, (long)(line - 1), SEEK_SET) == 0 &&
           fgetc(checks) == 1;
}

bool nil_todo_check_write(FILE *checks, uint32_t line, bool checked) {
    if (!line || fseek(checks, 0, SEEK_END) != 0) return false;
    long end = ftell(checks);
    if (end < 0) return false;

    // FatFs may leave unwritten holes uninitialized, so fill skipped lines.
    static const char zeros[64];
    long offset = (long)(line - 1);
    while (end < offset) {
        size_t n = (size_t)(offset - end);
        if (n > sizeof(zeros)) n = sizeof(zeros);
        if (fwrite(zeros, 1, n, checks) != n) return false;
        end += (long)n;
    }
    return fseek(checks, offset, SEEK_SET) == 0 && fputc(checked ? 1 : 0, checks) != EOF;
}
