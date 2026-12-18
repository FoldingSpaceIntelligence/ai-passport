#include <assert.h>
#include <string.h>

#include "nil_todo.h"

static void test_recent(void) {
    uint32_t now = 1700000000;
    assert(!nil_todo_recent(0, now));
    assert(!nil_todo_recent(now, 0));
    assert(!nil_todo_recent(now + 1, now));
    assert(nil_todo_recent(now, now));
    assert(nil_todo_recent(now - NIL_TODO_AGE_S + 1, now));
    assert(!nil_todo_recent(now - NIL_TODO_AGE_S, now));
}

static void test_minutes(void) {
    FILE *minutes = tmpfile();
    assert(minutes);
    fputs("纪要：团队完成了评审。\r\n"
          "- 设计已经过审。\r\n"
          "- 小王负责更新文档。\r\n"
          "- 待办：约下次评审\r\n"
          "**行动项：**\r\n"
          "\r\n"
          "1、补充样本数据\r\n"
          "- [ ] 核对报告\r\n"
          "- 下一步：复查金额\r\n"
          "- 老周整理报价\r\n"
          "### 结论\r\n"
          "- 负责人已经改变。\r\n"
          "**待办事项**：\r\n"
          "- 暂无\r\n"
          "- [x] 复测网络", minutes);
    rewind(minutes);

    const struct { uint32_t line; const char *text; } expected[] = {
        { 3, "小王负责更新文档。" }, { 4, "约下次评审" }, { 7, "补充样本数据" },
        { 8, "核对报告" }, { 9, "复查金额" }, { 10, "老周整理报价" },
        { 15, "复测网络" },
    };
    uint32_t line = 0;
    nil_todo_section_t section = NIL_TODO_UNLABELED;
    char text[NIL_TODO_TEXT_BYTES];
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        assert(nil_todo_next(minutes, &line, &section, text));
        assert(line == expected[i].line && strcmp(text, expected[i].text) == 0);
    }
    assert(!nil_todo_next(minutes, &line, &section, text));
    fclose(minutes);
}

static void test_long_item(void) {
    FILE *minutes = tmpfile();
    assert(minutes);
    fputs("待办：", minutes);
    for (int i = 0; i < 200; i++) fputs("测", minutes);
    fputs("\n- Dated follow-up\n", minutes);
    rewind(minutes);
    uint32_t line = 0;
    nil_todo_section_t section = NIL_TODO_UNLABELED;
    char text[NIL_TODO_TEXT_BYTES];
    assert(nil_todo_next(minutes, &line, &section, text) && line == 1);
    assert(strlen(text) == 255 && strcmp(text + 252, "测") == 0);
    assert(nil_todo_next(minutes, &line, &section, text) && line == 2);
    assert(strcmp(text, "Dated follow-up") == 0);
    assert(!nil_todo_next(minutes, &line, &section, text));
    fclose(minutes);
}

static void test_check_marks(void) {
    FILE *checks = tmpfile();
    assert(checks);
    assert(!nil_todo_check_read(NULL, 1));
    assert(!nil_todo_check_read(checks, 1));
    assert(!nil_todo_check_write(checks, 0, true));
    assert(nil_todo_check_write(checks, 140, true));
    assert(nil_todo_check_write(checks, 2, true));
    assert(nil_todo_check_read(checks, 2));
    assert(!nil_todo_check_read(checks, 139));
    assert(nil_todo_check_read(checks, 140));
    assert(nil_todo_check_write(checks, 140, false));
    rewind(checks);
    assert(nil_todo_check_read(checks, 2));
    assert(!nil_todo_check_read(checks, 140));
    fclose(checks);
}

int main(void) {
    test_recent();
    test_minutes();
    test_long_item();
    test_check_marks();
    puts("test_nil_todo: PASS");
    return 0;
}
