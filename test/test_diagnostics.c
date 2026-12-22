#include <stdio.h>
#include <string.h>

#include "../include/edn.h"
#include "test_framework.h"

static void check_output(const edn_result_t* result, const char* source, const char* input,
                         size_t length, const char* expected) {
    FILE* fp = tmpfile();
    assert(fp);
    int status = edn_print_error(fp, source, input, length, result);
    rewind(fp);
    char text[1024];
    size_t n = fread(text, 1, sizeof(text) - 1, fp);
    text[n] = '\0';
    fclose(fp);
    assert_int_eq(status, 0);
    assert_str_eq(text, expected);
    assert_uint_eq(n, strlen(expected));
}

TEST(mismatched_delimiter) {
    const char* input = "{:ports [8080\n         8081}\n :debug true}";
    edn_result_t r = edn_read_document(input, 0);
    assert(r.error == EDN_ERROR_UNMATCHED_DELIMITER);
    check_output(&r, "config.edn", input, 0,
                 "config.edn:2:14: error: Mismatched closing delimiter in vector\n"
                 "1 | {:ports [8080\n"
                 "2 |          8081}\n"
                 "  |              ^ expected ']'\n");
    assert_uint_eq(r.error_start.offset, 8);
    assert_uint_eq(r.error_end.column, 15);
    check_output(&r, "config.edn", NULL, 0,
                 "config.edn:2:14: error: Mismatched closing delimiter in vector\n");
}

TEST(delimiter_hints) {
    edn_result_t r = edn_read("(]", 0);
    check_output(&r, NULL, "(]", 0,
                 "<input>:1:2: error: Mismatched closing delimiter in list\n"
                 "1 | (]\n  |  ^ expected ')'\n");
    r = edn_read("{]", 0);
    check_output(&r, NULL, "{]", 0,
                 "<input>:1:2: error: Mismatched closing delimiter in map\n"
                 "1 | {]\n  |  ^ expected '}'\n");
    r = edn_read("#{)", 0);
    check_output(&r, NULL, "#{)", 0,
                 "<input>:1:3: error: Mismatched closing delimiter in set\n"
                 "1 | #{)\n  |   ^ expected '}'\n");
}

TEST(line_numbers_and_whitespace) {
    const char* input = "\n\n\n\n\n\n\n\n; comment\r\n\t}\r\n";
    edn_result_t r = edn_read(input, 0);
    check_output(&r, NULL, input, 0,
                 "<input>:10:2: error: Unmatched closing delimiter '}'\n"
                 " 9 | ; comment\n"
                 "10 |     }\n"
                 "   |     ^\n");
}

TEST(utf8_and_control_bytes) {
    const char input[] = {'[', 'a', 0, 27, ' ', (char) 0xcf, (char) 0x80, '}'};
    edn_result_t r = edn_read(input, sizeof(input));
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    check_output(&r, NULL, input, sizeof(input),
                 "<input>:1:8: error: Mismatched closing delimiter in vector\n"
                 "1 | [a\\x00\\x1B \xcf\x80}\n"
                 "  |             ^ expected ']'\n");
#else
    check_output(&r, NULL, input, sizeof(input),
                 "<input>:1:2: error: Invalid identifier\n"
                 "1 | [a\\x00\\x1B \xcf\x80}\n"
                 "  |  ^~~~~~~~~\n");
#endif
}

TEST(mark_range) {
    const char* input = "\"hello";
    edn_result_t r = edn_read(input, 0);
    check_output(&r, NULL, input, 0,
                 "<input>:1:1: error: Unterminated string\n"
                 "1 | \"hello\n  | ^~~~~~\n");
}

TEST(end_of_input) {
    edn_result_t r = edn_read("", 0);
    check_output(&r, NULL, "", 0, "<input>:1:1: error: Unexpected end of input\n1 | \n  | ^\n");
    r = edn_read("[1\n", 0);
    check_output(&r, NULL, "[1\n", 0,
                 "<input>:2:1: error: Unterminated vector (missing ']')\n"
                 "1 | [1\n2 | \n  | ^\n");
}

TEST(bounded_excerpt) {
    char input[8192];
    memset(input, ' ', sizeof(input));
    input[4096] = ')';
    edn_result_t r = edn_read(input, sizeof(input));
    char expected[512];
    snprintf(expected, sizeof(expected),
             "<input>:1:4097: error: Unmatched closing delimiter ')'\n"
             "1 | ...%60s)%59s...\n  | %63s^\n",
             "", "", "");
    check_output(&r, NULL, input, sizeof(input), expected);
    check_output(&r, NULL, input, 1, "<input>:1:4097: error: Unmatched closing delimiter ')'\n");
}

TEST(no_location_and_success) {
    edn_result_t r = edn_read(NULL, 0);
    check_output(&r, "config", NULL, 0, "config: error: Input is NULL\n");
    assert_int_eq(edn_print_error(NULL, NULL, NULL, 0, &r), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(edn_print_error(stderr, NULL, NULL, 0, NULL), -EDN_ERROR_INVALID_ARGUMENT);
    r = edn_read("42", 0);
    check_output(&r, NULL, "42", 0, "");
    edn_free(r.value);
}

int main(void) {
    RUN_TEST(mismatched_delimiter);
    RUN_TEST(delimiter_hints);
    RUN_TEST(line_numbers_and_whitespace);
    RUN_TEST(utf8_and_control_bytes);
    RUN_TEST(mark_range);
    RUN_TEST(end_of_input);
    RUN_TEST(bounded_excerpt);
    RUN_TEST(no_location_and_success);
    TEST_SUMMARY("diagnostics");
}
