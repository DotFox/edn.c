#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../include/edn.h"
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
#include "../src/edn_internal.h"
#endif
#include "test_framework.h"

typedef struct {
    char text[1024];
    size_t used, events;
    const char* input;
    size_t input_length;
    size_t action_at;
    edn_reader_action_t action;
    bool ranges;
    const edn_value_t* vector;
    size_t index;
} capture_t;

static size_t capture_length(const capture_t* capture) {
    return capture->input_length ? capture->input_length : strlen(capture->input);
}

static void check_position(const capture_t* capture, edn_error_position_t pos) {
    size_t line = 1, column = 1;
    assert(pos.offset <= capture_length(capture));
    for (size_t i = 0; i < pos.offset; i++) {
        if (capture->input[i] == '\n') {
            line++;
            column = 1;
        } else {
            column++;
        }
    }
    assert_uint_eq(pos.line, line);
    assert_uint_eq(pos.column, column);
}

static void record_event(const edn_event_t* e, capture_t* capture) {
    check_position(capture, e->start);
    check_position(capture, e->end);
    check_position(capture, e->form_start);
    assert(e->form_start.offset <= e->start.offset);
    assert(e->end.offset > e->start.offset);
    if (e->kind == EDN_EVENT_SKIPPED) {
        assert(!e->value && e->type == EDN_TYPE_NIL);
        assert(e->form_start.offset == e->start.offset);
    }
    const char* token = capture->input + e->start.offset;
    size_t n = e->end.offset - e->start.offset;
    if (e->value) {
        size_t start, end;
        assert(edn_source_position(e->value, &start, &end));
        assert_uint_eq(start, e->start.offset + (e->kind != EDN_EVENT_VALUE));
        assert_uint_eq(end, e->end.offset);
        assert(e->type == edn_type(e->value));
        edn_value_t* expected;
        if (capture->vector) {
            expected = edn_vector_get(capture->vector, capture->index++);
            size_t first, last;
            assert(edn_source_position(expected, &first, &last));
            assert_uint_eq(first, start);
            assert_uint_eq(last, end);
        } else {
            expected = edn_read_document(capture->input + start, end - start).value;
        }
        assert(expected && edn_type(expected) == e->type);
        size_t want_len, got_len;
        char* want = edn_write_string(expected, NULL, &want_len);
        char* got = edn_write_string(e->value, NULL, &got_len);
        assert(want && got && want_len == got_len && !memcmp(got, want, want_len));
        free(got);
        free(want);
        if (!capture->vector)
            edn_free(expected);
    } else if (e->kind == EDN_EVENT_BEGIN || e->kind == EDN_EVENT_END) {
        bool begin = e->kind == EDN_EVENT_BEGIN;
        switch (e->type) {
            case EDN_TYPE_LIST:
                assert(*token == (begin ? '(' : ')'));
                break;
            case EDN_TYPE_VECTOR:
                assert(*token == (begin ? '[' : ']'));
                break;
            case EDN_TYPE_MAP:
                assert(*token == (begin ? '{' : '}'));
                break;
            case EDN_TYPE_SET:
                assert(begin ? n == 2 && !memcmp(token, "#{", 2) : *token == '}');
                break;
            default:
                assert(false);
        }
    }
    if (capture->ranges) {
        token = capture->input + e->form_start.offset;
        n = e->end.offset - e->form_start.offset;
    }
    assert(capture->used + n + 5 < sizeof(capture->text));
    if (capture->used)
        capture->text[capture->used++] = ' ';
    capture->text[capture->used++] = (char) ('0' + e->depth);
    if (e->kind == EDN_EVENT_SKIPPED)
        capture->text[capture->used++] = '!';
    memcpy(capture->text + capture->used, token, n);
    capture->used += n;
    if (e->is_map_key)
        capture->text[capture->used++] = '*';
    capture->text[capture->used] = 0;
    capture->events++;
}

static edn_reader_action_t capture_event(const edn_event_t* e, void* context) {
    capture_t* capture = context;
    record_event(e, capture);
    return capture->events == capture->action_at ? capture->action : EDN_READER_CONTINUE;
}

static edn_result_t read_split(capture_t* capture, size_t split,
                               const edn_reader_options_t* options) {
    const char* input = capture->input;
    size_t length = capture_length(capture);
    edn_reader_t* reader = edn_reader_create_with_options(capture_event, capture, options);
    edn_result_t result = {0};
    if (!split) {
        for (size_t i = 0; i < length && !result.error; i++) {
            char byte = input[i];
            result = edn_reader_feed(reader, &byte, 1);
        }
    } else {
        result = edn_reader_feed(reader, input, split);
        if (!result.error)
            result = edn_reader_feed(reader, NULL, 0);
        if (!result.error)
            result = edn_reader_feed(reader, input + split, length - split);
    }
    if (!result.error)
        result = edn_reader_finish(reader);
    edn_reader_destroy(reader);
    return result;
}

static void check_events(const char* input, size_t at, edn_reader_action_t action,
                         const char* expected, bool ranges) {
    size_t length = strlen(input);
    for (size_t split = 0; split <= length; split++) {
        capture_t capture = {.input = input, .action_at = at, .action = action, .ranges = ranges};
        edn_reader_options_t options = {.struct_size = sizeof(options), .report_skips = ranges};
        assert(read_split(&capture, split, &options).error == EDN_OK);
        assert_str_eq(capture.text, expected);
    }
}

static void check_splits(const char* input, size_t at, edn_reader_action_t action,
                         const char* expected) {
    check_events(input, at, action, expected, false);
}

TEST(form_ranges) {
    check_events("#a #b [1]", 0, EDN_READER_CONTINUE, "0#a 0#b 0[ 11 0#a #b [1]", true);
    check_events(" #a #_2 3", 0, EDN_READER_CONTINUE, "0#a 0#a #_2 3", true);
    check_events("{:x #_1 #tag [2\n3] :y 4}", 2, EDN_READER_SKIP_NEXT,
                 "0{ 1:x* 1!#tag [2\n3] 1:y* 14 0{:x #_1 #tag [2\n3] :y 4}", true);
    check_events("[#x 1 2]", 2, EDN_READER_SKIP_NEXT, "0[ 1#x 1!#x 1 12 0[#x 1 2]", true);
    check_events("{[1] 2 :x #_3 4}", 1, EDN_READER_SKIP_REST,
                 "0{ 1![1]* 1!2 1!:x* 1!4 0{[1] 2 :x #_3 4}", true);
    check_events("1 [2] 3", 1, EDN_READER_SKIP_REST, "01 0![2] 0!3", true);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    check_events("^:a #:ns {:x 2}", 0, EDN_READER_CONTINUE,
                 "0^ 0:a 0#:ns 0{ 1:x* 12 0^:a #:ns {:x 2}", true);
    check_events("[#:ns{}]", 1, EDN_READER_SKIP_NEXT, "0[ 1!#:ns{} 0[#:ns{}]", true);
#endif
}

TEST(streaming) {
    const char* input = "[1 23] tail";
    capture_t capture = {.input = input};
    edn_reader_t* r = edn_reader_create(capture_event, &capture, 0);
    assert(r);
    assert(!edn_reader_feed(r, input, 4).error);
    assert_str_eq(capture.text, "0[ 11");
    assert(!edn_reader_feed(r, input + 4, strlen(input) - 4).error);
    assert_str_eq(capture.text, "0[ 11 123 0]");
    assert(!edn_reader_finish(r).error);
    assert_str_eq(capture.text, "0[ 11 123 0] 0tail");
    assert(edn_reader_finish(r).error == EDN_ERROR_INVALID_STATE);
    assert(edn_reader_feed(r, input, 1).error == EDN_ERROR_INVALID_STATE);
    edn_reader_destroy(r);
}

TEST(boundaries) {
    check_splits("; x\n #_ #_1 2 ; y", 0, 0, "");
    check_splits(
        "{:x #t/a [\\] \\; \\newline \\\xCE\xBB \"ab\\\"\n\xCE\xBB\\\\\"] ; }\n [] #{nil ##Inf}}",
        0, 0,
        "0{ 1:x* 1#t/a 1[ 2\\] 2\\; 2\\newline 2\\\xCE\xBB 2\"ab\\\"\n\xCE\xBB\\\\\" 1] 1[ 1]* 1#{ "
        "2nil "
        "2##Inf 1} 0}");
    check_splits("(true,false -2.5e+4 123456789012345678901234567890N) :last", 0, 0,
                 "0( 1true 1false 1-2.5e+4 1123456789012345678901234567890N 0) 0:last");
    check_splits("\"\"\"a\"\"\"", 0, 0, "0\"\" 0\"a\" 0\"\"");
    check_splits("[[[[[[[[[]]]]]]]]]", 0, 0,
                 "0[ 1[ 2[ 3[ 4[ 5[ 6[ 7[ 8[ 8] 7] 6] 5] 4] 3] 2] 1] 0]");
}

TEST(skip_form) {
    check_splits("{:drop #_ [1] #tag #_2 (#{\\} \"\\\"}\"} ; }\n[3]) :keep 9}", 2,
                 EDN_READER_SKIP_NEXT, "0{ 1:drop* 1:keep* 19 0}");
    check_splits("[1 #_2 #_ #_3 4 5 6]", 2, EDN_READER_SKIP_NEXT, "0[ 11 16 0]");
    check_splits("[() #a #b [1] 2]", 3, EDN_READER_SKIP_NEXT, "0[ 1( 1) 12 0]");
    check_splits("#tag [1] 42", 1, EDN_READER_SKIP_NEXT, "0#tag 042");
    check_splits("[1] 2", 2, EDN_READER_SKIP_NEXT, "0[ 11 0] 02");
    check_splits("[12x 1]", 1, EDN_READER_SKIP_NEXT, "0[ 11 0]");
    check_splits("1 \"\\q\" 3", 1, EDN_READER_SKIP_NEXT, "01 03");
}

TEST(skip_remainder) {
    check_splits("[1 (2 3 #{4}) 5]", 4, EDN_READER_SKIP_REST, "0[ 11 1( 22 1) 15 0]");
    check_splits("{[1 #tag \"x\"] 9}", 2, EDN_READER_SKIP_REST, "0{ 1[ 1]* 19 0}");
    check_splits("[#tag 1 2] 3", 2, EDN_READER_SKIP_REST, "0[ 1#tag 0] 03");
    check_splits("1 #tag [2] 3", 1, EDN_READER_SKIP_REST, "01");
}

static edn_result_t read_bytes(const char* input, edn_reader_action_t action) {
    capture_t capture = {.input = input, .action_at = 1, .action = action};
    edn_reader_options_t options = {.max_depth = 3};
    return read_split(&capture, 0, &options);
}

static void compare_error(const char* input) {
    edn_result_t expected = edn_read_document(input, 0);
    assert(expected.error != EDN_OK);
    for (size_t split = 0; split <= strlen(input); split++) {
        capture_t capture = {.input = input};
        edn_result_t got = read_split(&capture, split, NULL);
        assert(got.error == expected.error);
        assert_str_eq(got.error_message, expected.error_message);
        assert_uint_eq(got.error_start.offset, expected.error_start.offset);
        assert_uint_eq(got.error_end.offset, expected.error_end.offset);
        check_position(&capture, got.error_start);
        check_position(&capture, got.error_end);
    }
}

static void compare_vector(const char* input) {
    edn_result_t tree = edn_read_document(input, 0);
    assert(tree.error == EDN_OK && edn_type(tree.value) == EDN_TYPE_VECTOR);
    for (size_t split = 0; split <= strlen(input); split++) {
        capture_t capture = {.input = input, .vector = tree.value};
        edn_result_t got = read_split(&capture, split, NULL);
        assert(got.error == EDN_OK);
        assert_uint_eq(capture.index, edn_vector_count(tree.value));
        assert_uint_eq(capture.events, capture.index + 2);
    }
    edn_free(tree.value);
}

TEST(literal_whitespace) {
    compare_vector("[\\, \\u000B \\u000C \\u001C]");
    const char whitespace[] = " \t\n\v\f\r\x1C\x1D\x1E\x1F";
    for (size_t i = 0; i < sizeof(whitespace) - 1; i++) {
        const char input[] = {'[', '\\', whitespace[i], ' ', '1', ']', '\0'};
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        compare_vector(input);
#else
        compare_error(input);
#endif
    }
}

TEST(scalar_parity) {
    compare_vector("[\\\b \\u0008 \\b]");
    compare_vector("[\\^ \"a^b\"]");
    compare_vector("[. .foo ..5 x.5 :.5 :.5/key ns/.5]");
    compare_vector("[ns/1 ns/#x ns/// :1/:x :#ns/a/b]");
    check_splits("#ns/+1 #ns/a/b 1", 0, 0, "0#ns/+1 0#ns/a/b 01");
    compare_vector("[nil true false :x y/z #_#tag [1] 0 -12 +4.5e-2 12N 3M ##Inf ##-Inf ##NaN]");
    compare_vector("[\\] \\; \\newline \\u03bb \"a\\\"b\" \"\" \"abc\nxyz\" ; tail\n]");
    compare_vector("[\"123456789012345\\nabcdefghijklmnopqrstuvwxyz\" \"plain\"]");
    compare_vector("[+, - \\x :ns/keyword \"x\\\\\" 1234]");
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    compare_vector("[.5 .123 .5foo .0/ns]");
    compare_vector("[2/3 16rff 0x11 \\o123 \"\\u03bb\"]");
#endif
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    compare_vector("[1_000 \"\"\"\n  string\n  \"\"\"]");
#endif
}

static void check_nul_identifier(const char* input, size_t length) {
    edn_result_t tree = edn_read_document(input, length);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    assert(tree.error == EDN_OK);
    size_t written;
    char* out = edn_write_string(tree.value, NULL, &written);
    assert(out && written == length && !memcmp(out, input, length));
    free(out);
#else
    assert(tree.error == EDN_ERROR_INVALID_SYNTAX);
#endif
    for (size_t split = 0; split <= length; split++) {
        capture_t capture = {.input = input, .input_length = length};
        edn_result_t got = read_split(&capture, split, NULL);
        assert_int_eq(got.error, tree.error);
        if (got.error) {
            assert_uint_eq(got.error_start.offset, tree.error_start.offset);
            assert_uint_eq(got.error_end.offset, tree.error_end.offset);
            assert_uint_eq(capture.events, 0);
        } else {
            assert_uint_eq(capture.events, input[0] == '#' ? 2 : 1);
        }
    }
    edn_free(tree.value);
}

TEST(nul_in_identifier) {
    check_nul_identifier("a\0b", 3);
    check_nul_identifier("\0x", 2);
    check_nul_identifier(":ns/a\0", 6);
    check_nul_identifier(":a\0b/x", 6);
    check_nul_identifier("#a\0b 1", 6);
}

TEST(trailing_colon) {
    compare_vector("[a:b :a:b ns/:x a:b/c a/b:/c :a/b:/c \\: \"foo:\"]");
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    compare_error("foo:/bar");
    compare_error("[:foo:/bar]");
    compare_error("[a:/b/c]");
    compare_error("[:a:/b/c]");
    compare_error("#ns:/tag 42");
    compare_error("foo:");
    compare_error("[:foo:]");
    compare_error("[ns/foo: 1]");
    compare_error("[#_ :ns/foo: 1]");
    compare_error("#ns/tag: 42");
    compare_error("#:ns:{:a 1}");
#else
    compare_vector("[foo: :foo: ns/foo: :ns/foo: foo:/bar :foo:/bar a:/b/c :a:/b/c]");
    check_splits("#ns:/tag 42", 0, 0, "0#ns:/tag 042");
    check_splits("#ns/tag: 42", 0, 0, "0#ns/tag: 042");
#endif
}

TEST(number_boundaries) {
    compare_vector("[1\\a 1N\\b +1.2\\space #_1\\c]");
    compare_vector("[1.0 1e3 1M 0.0M -1.0e3M]");
#if defined(EDN_ENABLE_EXPERIMENTAL_EXTENSION) && defined(EDN_ENABLE_CLOJURE_EXTENSION)
    compare_vector("[3/1_000 0/1__000 -1_500/2_000 1/9_223_372_036_854_775_808]");
    compare_error("[3/1_0_]");
    compare_error("[0\n 0/1__]");
    compare_error("[0/0_1]");
#else
    compare_error("3/1_000");
    compare_error("0/1_000");
#endif
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    compare_vector("[1__2.3__4e+1__0 0.5__0M]");
    compare_error("[1.2_]");
    compare_error("[0\n -1e+2__ 3]");
    compare_error("1e2_");
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    compare_vector("[0xA__B 07__7 36rM_N]");
    compare_vector("[0x10000000000000000__FF -0x8000_0000_0000_0000]");
    compare_error("[0x10000000000000000__]");
    compare_error("[0xF_FM]");
    compare_error("[02_3M]");
    compare_error("[2r10_1M]");
    compare_error("[0xFF_N]");
    compare_error("[07_7_, 1]");
#endif
#endif
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    compare_vector("[1/2\\a 0xff\\b]");
    compare_vector("[1. 1.e3 1.M -0. +0.E-2M]");
    compare_vector("[0M 42M 1.50M 1e3M 0xFFN 077N 23rM 36rAM]");
    compare_error("0xFFM");
    compare_error("0x10000000000000000M");
    compare_error("[0\n -023M]");
    compare_error("[2r101M 1]");
    compare_error("22r1M");
#else
    compare_error("1.");
    compare_error("[0\n 1.e3]");
    compare_error("[#_1.M 2]");
    compare_error("[-0.]");
#endif
}

TEST(scalar_error_ranges) {
    compare_error("[:^foo x]");
    compare_error("[ns/^foo x]");
    compare_error("[a^b]");
#ifndef EDN_ENABLE_CLOJURE_EXTENSION
    compare_error("[a^b x]");
    compare_error("[#tag^:m x]");
    compare_error("^foo x");
    compare_error("^{:a 1} x");
    compare_error("[#_ ^:private x]");
    compare_error(".5");
    compare_error("[0\n .5foo]");
    compare_error("[#_.0/ns 1]");
#endif
    compare_error("[:/name]");
    compare_error("[ns/a/b::c]");
    compare_error("#ns/a/b@ 1");
    compare_error("#false 1");
    compare_error("\\u1");
    compare_error("[\\u1\n 0]");
    compare_error("[\\u12Z3 0]");
    compare_error("#\vtag 1");
    compare_error("[\"a\n\\q1234567890123456789\"]");
    compare_error("[##wrong 0]");
    compare_error("[#_##wrong\n 1]");
}

TEST(structural_errors) {
    const char* cases[] = {
        "]",           "  )",      "}",     "(]",     "[1\n 2)",  " { :x 42 ]",
        "#{)",         " [(",      "( [1",  "{:x",    "#{1",      "{:x}",
        "{:x #_2 ]",   "[#_ \n]",  "#_",    "#tag",   "#tag ]",   "[#tag]",
        "[1 #_",       "#",        "(#",    "# x",    "#1",       "[1\n \"x\\q\"]",
        "[1\n 12abc]", "\\",
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        "#:ns{:x 1]",  "#:ns {:x", "#:ns ", "#:ns [", "#:a/b {}", "[^]",
        "[^:a ]",
#endif
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        compare_error(cases[i]);
        if (current_test_failed)
            return;
    }
}

TEST(discard_validation) {
    compare_error("[#_12abc 1]");
    compare_error("[#_ [\"\\q\"] 1]");
    compare_error("[#_ #tag \\bad 1]");
    compare_error("[#_ #_12x 1 2]");
    compare_error("[#_ #true 1 2]");
    assert(read_bytes("[#_12x 1]", EDN_READER_SKIP_NEXT).error == EDN_ERROR_INVALID_NUMBER);
    check_splits("[#_ #tag {:x 2} 3]", 0, 0, "0[ 13 0]");
    check_splits("[[#_12x 1] 2]", 1, EDN_READER_SKIP_NEXT, "0[ 12 0]");
    check_splits("[#_12x 1]", 1, EDN_READER_SKIP_REST, "0[ 0]");
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    check_splits("#_ #:ns {:x ^:a [1/2]} 3", 0, 0, "03");
#endif
}

static void check_limit(const char* input, size_t limit, size_t error_start, bool skip) {
    edn_reader_options_t options = {.max_token_size = limit, .retention_limit = 1};
    size_t length = strlen(input);
    for (size_t split = 0; split <= length; split++) {
        capture_t capture = {
            .input = input, .action_at = skip ? 1 : 0, .action = EDN_READER_SKIP_NEXT};
        edn_result_t r = read_split(&capture, split, &options);
        if (error_start == SIZE_MAX) {
            assert(r.error == EDN_OK);
        } else {
            assert(r.error == EDN_ERROR_TOKEN_TOO_LARGE);
            assert_uint_eq(r.error_start.offset, error_start);
            assert_uint_eq(r.error_end.offset, error_start + limit + 1);
            check_position(&capture, r.error_start);
            check_position(&capture, r.error_end);
        }
    }
}

TEST(tag_depth) {
    const char* inputs[] = {"[#tag 1]", "[#true 0]", "[#1]", "[# ", "[#"};
    edn_parse_options_t opts = {.max_depth = 1};
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        const char* input = inputs[i];
        edn_result_t expected = edn_read_with_options(input, 0, &opts);
        assert(expected.error == EDN_ERROR_MAX_DEPTH_EXCEEDED);
        capture_t capture = {.input = input};
        edn_reader_t* reader = edn_reader_create(capture_event, &capture, 1);
        assert(reader);
        assert(!edn_reader_feed(reader, input, 2).error);
        edn_result_t result =
            input[2] ? edn_reader_feed(reader, input + 2, 1) : edn_reader_finish(reader);
        edn_reader_destroy(reader);
        assert_int_eq(result.error, expected.error);
        assert_uint_eq(result.error_start.offset, expected.error_start.offset);
        assert_uint_eq(result.error_end.offset, expected.error_end.offset);
    }
    capture_t capture = {.input = "[##Inf]"};
    edn_reader_options_t options = {.max_depth = 1};
    assert(!read_split(&capture, 2, &options).error);
}

TEST(token_limits) {
    check_limit("\"abc\\\"defghijk\"", 4, 0, false);
    check_limit("\"abc\\\"defghijk\"", 5, 0, false);
    check_limit("[#abc 1]", 1, 1, false);
    check_limit("[\\abc]", 1, 1, false);
    check_limit("123456789012345", 4, 0, false);
    check_limit("[123 456]", 3, SIZE_MAX, false);
    check_limit("[1234]", 3, 1, false);
    check_limit("#_12345 6", 3, 2, false);
    check_limit("[#tag 1]", 3, 1, false);
    check_limit("\"a\nbc\"", 3, 0, false);
    check_limit("\"a\nbc\"", 6, SIZE_MAX, false);
    check_limit("[\\newline]", 4, 1, false);
    check_limit("[#_1 #{2}]", 1, SIZE_MAX, false);
    check_limit("[#tag [123456 \"abcdef\"] 1]", 1, SIZE_MAX, true);
    check_limit("[; long comment\n 1]", 1, SIZE_MAX, false);
    check_limit("\"\"\"\"", 2, SIZE_MAX, false);
    check_limit("\"\"", 1, 0, false);
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    check_limit("\"\"\"\nx\"\"\"", 2, 0, false);
    check_limit("\"\"\"\nx\"\"\"", 8, SIZE_MAX, false);
#endif

    edn_reader_options_t options = {.struct_size = offsetof(edn_reader_options_t, max_token_size),
                                    .max_depth = 1,
                                    .max_token_size = 1};
    capture_t capture = {.input = "[123 [0]]"};
    edn_reader_t* r = edn_reader_create_with_options(capture_event, &capture, &options);
    assert(r);
    assert(edn_reader_feed(r, capture.input, strlen(capture.input)).error ==
           EDN_ERROR_MAX_DEPTH_EXCEEDED);
    edn_reader_destroy(r);

    options = (edn_reader_options_t) {.max_token_size = 8};
    r = edn_reader_create_with_options(capture_event, &capture, &options);
    assert(r);
    assert(!edn_reader_feed(r, "12345678", 8).error);
    assert(edn_reader_feed(r, "9", 1).error == EDN_ERROR_TOKEN_TOO_LARGE);
    edn_reader_destroy(r);
}

TEST(errors) {
    assert(!edn_reader_create(NULL, NULL, 0));
    assert(edn_reader_feed(NULL, NULL, 0).error == EDN_ERROR_INVALID_ARGUMENT);
    assert(edn_reader_finish(NULL).error == EDN_ERROR_INVALID_ARGUMENT);
    edn_reader_destroy(NULL);
    assert(read_bytes("[1 2]", EDN_READER_ABORT).error == EDN_ERROR_ABORTED);
    assert(read_bytes("[{1}]", EDN_READER_SKIP_NEXT).error == EDN_ERROR_INVALID_SYNTAX);
    assert(read_bytes("[[)]", EDN_READER_SKIP_REST).error == EDN_ERROR_UNMATCHED_DELIMITER);
    assert(read_bytes("[[[[]]]]", EDN_READER_SKIP_REST).error == EDN_ERROR_MAX_DEPTH_EXCEEDED);
    assert(read_bytes("[#_]", EDN_READER_SKIP_NEXT).error == EDN_ERROR_INVALID_DISCARD);
    assert(read_bytes("1 #x", EDN_READER_SKIP_NEXT).error == EDN_ERROR_UNEXPECTED_EOF);
    assert(read_bytes("1 \"abc\\", EDN_READER_SKIP_NEXT).error == EDN_ERROR_INVALID_STRING);
    assert(read_bytes("1 (", EDN_READER_SKIP_NEXT).error == EDN_ERROR_UNTERMINATED_COLLECTION);
    assert(read_bytes("1 \\", EDN_READER_SKIP_NEXT).error == EDN_ERROR_INVALID_CHARACTER);
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
TEST(skip_metadata) {
    check_events("[^:a [f] g]", 2, EDN_READER_SKIP_REST, "0[ 1^ 1!^:a [f] 1!g 0[^:a [f] g]", true);
    check_events("[^:a f g]", 2, EDN_READER_SKIP_NEXT, "0[ 1^ 1!:a 1^:a f 1g 0[^:a f g]", true);
}

TEST(clojure) {
    check_splits("[a^b x :k^:m y]", 0, 0, "0[ 1a 1^ 1b 1x 1:k 1^ 1:m 1y 0]");
    check_splits("[#tag^:m x]", 0, 0, "0[ 1#tag 1^ 1:m 1x 0]");
    check_splits("[1^:m x \\a^:m y]", 0, 0, "0[ 11 1^ 1:m 1x 1\\a 1^ 1:m 1y 0]");
    check_splits("[#_a^:m x]", 0, 0, "0[ 1^ 1:m 1x 0]");
    check_splits("^foo x", 0, 0, "0^ 0foo 0x");
    check_splits("#:ns {:x ^:a [1/2]}", 0, 0, "0#:ns 0{ 1:x* 1^ 1:a 1[ 21/2 1] 0}");
    check_splits("[^:a #:ns {:x 1} 2]", 1, EDN_READER_SKIP_NEXT, "0[ 12 0]");
    check_splits("#:ns {:x 1} 2", 1, EDN_READER_SKIP_NEXT, "0#:ns 02");
    assert(read_bytes("#:ns []", 0).error == EDN_ERROR_INVALID_SYNTAX);
}
#endif

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
TEST(text_block_limit) {
    char lines[4096];
    memset(lines, '\n', sizeof(lines));
    capture_t capture = {.input = ""};
    edn_reader_t* reader = edn_reader_create(capture_event, &capture, 0);
    assert(reader);
    assert(!edn_reader_feed(reader, "\"\"\"\n", 4).error);
    for (size_t i = 0; i < EDN_TEXT_BLOCK_MAX_LINES / sizeof(lines) - 1; i++)
        assert(!edn_reader_feed(reader, lines, sizeof(lines)).error);
    assert(!edn_reader_feed(reader, lines, sizeof(lines) - 1).error);
    edn_result_t r = edn_reader_feed(reader, lines, sizeof(lines));
    edn_reader_destroy(reader);
    assert(r.error == EDN_ERROR_INVALID_STRING);
    assert_str_eq(r.error_message, "Text block exceeds maximum line count");
    assert_uint_eq(r.error_start.offset, 0);
    assert_uint_eq(r.error_end.offset, 4 + EDN_TEXT_BLOCK_MAX_LINES);
}

TEST(text_block) {
    compare_error("\"\"\"\n");
    compare_error("\"\"\"\nhello\n");
    compare_error("\"\"\"\nhello");

    check_splits("\"\"\"\nx\\\"\"\"y\"\"\" 2", 0, 0, "0\"\"\"\nx\\\"\"\"y\"\"\" 02");
    check_splits("[\"\"\"\n ] }\"\"\" 2]", 1, EDN_READER_SKIP_NEXT, "0[ 12 0]");
}
#endif

int main(void) {
    RUN_TEST(streaming);
    RUN_TEST(form_ranges);
    RUN_TEST(boundaries);
    RUN_TEST(skip_form);
    RUN_TEST(skip_remainder);
    RUN_TEST(literal_whitespace);
    RUN_TEST(scalar_parity);
    RUN_TEST(nul_in_identifier);
    RUN_TEST(trailing_colon);
    RUN_TEST(number_boundaries);
    RUN_TEST(scalar_error_ranges);
    RUN_TEST(structural_errors);
    RUN_TEST(discard_validation);
    RUN_TEST(tag_depth);
    RUN_TEST(token_limits);
    RUN_TEST(errors);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    RUN_TEST(skip_metadata);
    RUN_TEST(clojure);
#endif
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    RUN_TEST(text_block_limit);
    RUN_TEST(text_block);
#endif
    TEST_SUMMARY("incremental reader");
}
