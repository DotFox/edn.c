/**
 * Token strictness tests.
 *
 * The reader must never return a value for a token it only partly consumed,
 * and must reject input that the EDN spec does not allow:
 * - '#' is a constituent of symbols and keywords
 * - '@', '`' and '~' are not valid in symbols and keywords
 * - DEL (0x7F) is a constituent like the other non-whitespace control characters
 * - ##Inf / ##-Inf / ##NaN must be followed by a delimiter
 * - string escapes are validated when the string is read
 * - a tag must start with an alphabetic character
 * - surrogate codepoints are not characters
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../include/edn.h"
#include "../src/edn_internal.h"
#include "test_framework.h"

/* --- helpers --- */

static bool read_fails(const char* input, edn_error_t expected) {
    edn_result_t r = edn_read(input, 0);
    bool ok = r.value == NULL && r.error == expected;
    if (!ok) {
        printf("\n    input: %s (error %d, expected %d)", input, (int) r.error, (int) expected);
    }
    edn_free(r.value);
    return ok;
}

/* True if `value` is a non-namespaced symbol (or keyword) named exactly `expected`. */
static bool is_named(const edn_value_t* value, edn_type_t type, const char* expected) {
    const char* ns = NULL;
    const char* name = NULL;
    size_t ns_len = 0;
    size_t name_len = 0;
    bool got = type == EDN_TYPE_KEYWORD ? edn_keyword_get(value, &ns, &ns_len, &name, &name_len)
                                        : edn_symbol_get(value, &ns, &ns_len, &name, &name_len);
    return got && edn_type(value) == type && ns == NULL && name_len == strlen(expected) &&
           memcmp(name, expected, name_len) == 0;
}

static bool reads_as(const char* input, edn_type_t type, const char* expected) {
    edn_result_t r = edn_read(input, 0);
    bool ok = r.error == EDN_OK && is_named(r.value, type, expected);
    if (!ok) {
        printf("\n    input: %s (error %d)", input, (int) r.error);
    }
    edn_free(r.value);
    return ok;
}

/* Padding that keeps the identifier scanner on its long-input path. */
#define LONG_TAIL " aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define MAX_IDENT 40

/* Build "aaaa<c>aaaa" of length `len` with `c` at `pos`, optionally followed by LONG_TAIL. */
static void build_identifier(char* out, size_t len, size_t pos, char c, bool with_tail) {
    memset(out, 'a', len);
    out[pos] = c;
    out[len] = '\0';
    if (with_tail) {
        memcpy(out + len, LONG_TAIL, sizeof(LONG_TAIL));
    }
}

typedef struct {
    char buf[64];
    size_t len;
} capture_t;

static int capture_cb(const char* data, size_t n, void* ctx) {
    capture_t* c = ctx;
    if (c->len + n + 1 > sizeof(c->buf)) {
        return -EDN_ERROR_OUT_OF_MEMORY;
    }
    memcpy(c->buf + c->len, data, n);
    c->len += n;
    c->buf[c->len] = '\0';
    return 0;
}

/* Emit one symbol/keyword/tag through a fresh emitter; returns the emit result. */
static int emit_name(int (*emit_fn)(edn_emitter_t*, const char*), const char* name,
                     capture_t* out) {
    edn_emitter_t* em = edn_emitter_create(capture_cb, out, NULL);
    if (em == NULL) {
        return -EDN_ERROR_OUT_OF_MEMORY;
    }
    int rc = emit_fn(em, name);
    edn_emitter_destroy(em);
    return rc;
}

/* --- '#' is a constituent character --- */

TEST(hash_inside_symbol) {
    assert(reads_as("a#", EDN_TYPE_SYMBOL, "a#"));
    assert(reads_as("a#b", EDN_TYPE_SYMBOL, "a#b"));
    assert(reads_as("nil#", EDN_TYPE_SYMBOL, "nil#"));
}

TEST(hash_inside_keyword) {
    assert(reads_as(":kw#kw", EDN_TYPE_KEYWORD, "kw#kw"));
    assert(reads_as(":kw#", EDN_TYPE_KEYWORD, "kw#"));
}

TEST(hash_inside_symbol_does_not_split_collection_element) {
    edn_result_t r = edn_read("[a#b c]", 0);
    assert_int_eq(r.error, EDN_OK);
    assert_uint_eq(edn_vector_count(r.value), 2);
    assert(is_named(edn_vector_get(r.value, 0), EDN_TYPE_SYMBOL, "a#b"));
    assert(is_named(edn_vector_get(r.value, 1), EDN_TYPE_SYMBOL, "c"));
    edn_free(r.value);
}

TEST(hash_inside_identifier_at_every_position) {
    char input[MAX_IDENT + sizeof(LONG_TAIL)];
    char expected[MAX_IDENT + 1];
    for (size_t len = 2; len <= MAX_IDENT; len++) {
        for (size_t pos = 1; pos < len; pos++) {
            build_identifier(expected, len, pos, '#', false);
            for (int with_tail = 0; with_tail <= 1; with_tail++) {
                build_identifier(input, len, pos, '#', with_tail != 0);
                assert(reads_as(input, EDN_TYPE_SYMBOL, expected));
            }
        }
    }
}

TEST(hash_still_dispatches_at_token_start) {
    edn_result_t r = edn_read("[a #{1} #_b #inst \"x\"]", 0);
    assert_int_eq(r.error, EDN_OK);
    assert_uint_eq(edn_vector_count(r.value), 3);
    assert_int_eq(edn_type(edn_vector_get(r.value, 1)), EDN_TYPE_SET);
    assert_int_eq(edn_type(edn_vector_get(r.value, 2)), EDN_TYPE_TAGGED);
    edn_free(r.value);
}

TEST(hash_does_not_terminate_number) {
    assert(read_fails("1#", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("1#foo", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("[1#_2]", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("1.5#{}", EDN_ERROR_INVALID_NUMBER));
}

TEST(hash_does_not_terminate_character) {
    assert(read_fails("\\a#", EDN_ERROR_INVALID_CHARACTER));
    assert(read_fails("[\\a#{}]", EDN_ERROR_INVALID_CHARACTER));
}

/* --- '@', '`', '~' are not constituent characters --- */

TEST(invalid_constituent_in_symbol) {
    assert(read_fails("a~b", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("a@b", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("a`b", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("a~", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("ns/a~b", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("[a b~]", EDN_ERROR_INVALID_SYNTAX));
}

TEST(invalid_leading_character_in_symbol) {
    assert(read_fails("@sym", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("~sym", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("`sym", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("[a @b]", EDN_ERROR_INVALID_SYNTAX));
}

TEST(invalid_constituent_in_keyword) {
    assert(read_fails(":a@b", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails(":~a", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails(":ns/a`b", EDN_ERROR_INVALID_SYNTAX));
}

TEST(invalid_constituent_in_tag) {
    assert(read_fails("#a~b 1", EDN_ERROR_INVALID_SYNTAX));
}

TEST(invalid_constituent_in_identifier_at_every_position) {
    const char invalid[] = {'@', '`', '~'};
    char input[MAX_IDENT + sizeof(LONG_TAIL)];
    for (size_t i = 0; i < sizeof(invalid); i++) {
        for (size_t len = 1; len <= MAX_IDENT; len++) {
            for (size_t pos = 0; pos < len; pos++) {
                for (int with_tail = 0; with_tail <= 1; with_tail++) {
                    build_identifier(input, len, pos, invalid[i], with_tail != 0);
                    assert(read_fails(input, EDN_ERROR_INVALID_SYNTAX));
                }
            }
        }
    }
}

TEST(invalid_constituent_does_not_terminate_number_or_character) {
    assert(read_fails("1~", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("[1@2]", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("\\a~", EDN_ERROR_INVALID_CHARACTER));
}

TEST(invalid_constituents_are_valid_character_literals) {
    edn_result_t r = edn_read("[\\@ \\` \\~]", 0);
    assert_int_eq(r.error, EDN_OK);
    assert_uint_eq(edn_vector_count(r.value), 3);
    uint32_t cp = 0;
    assert(edn_character_get(edn_vector_get(r.value, 2), &cp));
    assert_uint_eq(cp, '~');
    edn_free(r.value);
}

/* --- DEL (0x7F) is a constituent character, as in clojure.edn --- */

TEST(del_inside_symbol_and_keyword) {
    assert(reads_as("a\x7F"
                    "b",
                    EDN_TYPE_SYMBOL,
                    "a\x7F"
                    "b"));
    assert(reads_as("a\x7F", EDN_TYPE_SYMBOL, "a\x7F"));
    assert(reads_as("\x7F", EDN_TYPE_SYMBOL, "\x7F"));
    assert(reads_as(":k\x7Fw", EDN_TYPE_KEYWORD, "k\x7Fw"));
}

TEST(del_does_not_split_collection_element) {
    edn_result_t one = edn_read("[a\x7F"
                                "b]",
                                0);
    assert_int_eq(one.error, EDN_OK);
    assert_uint_eq(edn_vector_count(one.value), 1);
    edn_free(one.value);

    edn_result_t three = edn_read("[a \x7F b]", 0);
    assert_int_eq(three.error, EDN_OK);
    assert_uint_eq(edn_vector_count(three.value), 3);
    assert(is_named(edn_vector_get(three.value, 1), EDN_TYPE_SYMBOL, "\x7F"));
    edn_free(three.value);
}

TEST(del_inside_tag) {
    edn_result_t r = edn_read("#t\x7Fg 1", 0);
    assert_int_eq(r.error, EDN_OK);
    const char* tag = NULL;
    size_t tag_len = 0;
    edn_value_t* wrapped = NULL;
    assert(edn_tagged_get(r.value, &tag, &tag_len, &wrapped));
    assert_uint_eq(tag_len, 3);
    edn_free(r.value);
}

TEST(del_does_not_terminate_other_tokens) {
    assert(read_fails("1\x7F", EDN_ERROR_INVALID_NUMBER));
    assert(read_fails("\\a\x7F", EDN_ERROR_INVALID_CHARACTER));
    assert(read_fails("##Inf\x7F", EDN_ERROR_INVALID_SYNTAX));
}

TEST(del_is_a_character_literal) {
    edn_result_t r = edn_read("\\\x7F", 0);
    assert_int_eq(r.error, EDN_OK);
    uint32_t cp = 0;
    assert(edn_character_get(r.value, &cp));
    assert_uint_eq(cp, 0x7F);
    edn_free(r.value);
}

TEST(emit_accepts_del_inside_identifier) {
    capture_t c = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_symbol,
                            "a\x7F"
                            "b",
                            &c),
                  0);
    assert_str_eq(c.buf, "a\x7F"
                         "b");
}

/* --- every identifier scan path agrees with the delimiter table --- */

TEST(identifier_scan_agrees_with_delimiter_table_at_every_position) {
    char input[MAX_IDENT + sizeof(LONG_TAIL)];
    for (int byte = 0; byte < 256; byte++) {
        if (byte == '/') {
            continue; /* Namespace separator: splits the name instead of ending it */
        }
        uint8_t kind = DELIMITER_TABLE[byte];
        for (size_t len = 2; len <= MAX_IDENT; len++) {
            for (size_t pos = 1; pos < len; pos++) {
                for (int with_tail = 0; with_tail <= 1; with_tail++) {
                    build_identifier(input, len, pos, (char) byte, with_tail != 0);
                    size_t input_len = len + (with_tail ? sizeof(LONG_TAIL) - 1 : 0);
                    edn_result_t r = edn_read(input, input_len);

                    /* 0: part of the name, 1: ends the name, 2: invalid identifier */
                    size_t expected_len = kind == 0 ? len : pos;
                    const char* name = NULL;
                    size_t name_len = 0;
                    bool invalid = kind == 2;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
                    invalid |= byte == ':' && pos + 1 == len;
#endif
                    bool ok = invalid ? r.error == EDN_ERROR_INVALID_SYNTAX
                                      : edn_symbol_get(r.value, NULL, NULL, &name, &name_len) &&
                                            name_len == expected_len;
                    if (!ok) {
                        printf("\n    byte 0x%02X at %zu of %zu, tail %d (error %d, length %zu)",
                               byte, pos, len, with_tail, (int) r.error, name_len);
                    }
                    edn_free(r.value);
                    assert(ok);
                }
            }
        }
    }
}

/* --- symbolic values must be followed by a delimiter --- */

TEST(symbolic_value_requires_delimiter) {
    assert(read_fails("##NaN123", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("##Inf-1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("##-Infx", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("##Inf#", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#{##Inf-1}", EDN_ERROR_INVALID_SYNTAX));
}

TEST(symbolic_value_before_closing_delimiter) {
    edn_result_t r = edn_read("[##NaN ##-Inf #{##Inf}]", 0);
    assert_int_eq(r.error, EDN_OK);
    assert_uint_eq(edn_vector_count(r.value), 3);
    double d = 0.0;
    assert(edn_double_get(edn_vector_get(r.value, 1), &d));
    assert(isinf(d) && d < 0);
    assert_uint_eq(edn_set_count(edn_vector_get(r.value, 2)), 1);
    edn_free(r.value);
}

/* --- string escapes are validated when the string is read --- */

TEST(string_unsupported_escape_fails_at_read) {
    assert(read_fails("\"\\x41\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("\"bad\\q\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("[\"ok\" \"\\x41\"]", EDN_ERROR_INVALID_STRING));
}

TEST(string_truncated_unicode_escape_fails_at_read) {
    assert(read_fails("\"\\u12\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("\"\\u\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("\"\\u12G4\"", EDN_ERROR_INVALID_STRING));
}

TEST(string_invalid_escape_fails_in_discarded_form) {
    assert(read_fails("[#_\"\\q\" 1]", EDN_ERROR_INVALID_STRING));
}

TEST(string_invalid_escape_error_range) {
    /* "ab\qcd" - the range covers the two bytes of the offending escape */
    edn_result_t r = edn_read("\"ab\\qcd\"", 0);
    assert_int_eq(r.error, EDN_ERROR_INVALID_STRING);
    assert_ptr_eq(r.value, NULL);
    assert_uint_eq(r.error_start.offset, 3);
    assert_uint_eq(r.error_end.offset, 5);
}

TEST(string_reports_first_invalid_escape) {
    edn_result_t r = edn_read("\"\\n\\\\\\q\\x\"", 0); /* "\n\\\q\x" */
    assert_int_eq(r.error, EDN_ERROR_INVALID_STRING);
    assert_uint_eq(r.error_start.offset, 5);
}

TEST(string_standard_escapes_still_read) {
    edn_result_t r = edn_read("\"a\\tb\\rc\\nd\\\\e\\\"f\"", 0);
    assert_int_eq(r.error, EDN_OK);
    size_t len = 0;
    const char* s = edn_string_get(r.value, &len);
    assert(s != NULL);
    assert_uint_eq(len, 11);
    assert_str_eq(s, "a\tb\rc\nd\\e\"f");
    edn_free(r.value);
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION

TEST(string_unicode_escape_reads_with_clojure_extension) {
    edn_result_t r = edn_read("\"caf\\u00E9\"", 0);
    assert_int_eq(r.error, EDN_OK);
    assert_str_eq(edn_string_get(r.value, NULL), "caf\xC3\xA9");
    edn_free(r.value);
}

TEST(string_surrogate_escape_fails_at_read) {
    assert(read_fails("\"\\uD800\"", EDN_ERROR_INVALID_STRING));
}

#else

TEST(string_unicode_escape_fails_without_clojure_extension) {
    assert(read_fails("\"caf\\u00E9\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("\"\\f\"", EDN_ERROR_INVALID_STRING));
    assert(read_fails("\"\\101\"", EDN_ERROR_INVALID_STRING));
}

#endif

/* --- a tag must start with an alphabetic character --- */

TEST(tag_must_start_with_alphabetic_character) {
    assert(read_fails("#=(+ 1 2)", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#1 2", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#!x 1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#?(:clj 1)", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#+ 1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#<x 1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#.x 1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("#/ 1", EDN_ERROR_INVALID_SYNTAX));
    assert(read_fails("[#-x 1]", EDN_ERROR_INVALID_SYNTAX));
}

TEST(tag_starting_with_letter_reads) {
    const char* inputs[] = {"#inst \"x\"", "#Tag 1", "#my.ns/tag [1]",
                            "#a#b 1",      "#a1 2",  "#\xC3\xBC 1" /* non-ASCII lead byte */};
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        edn_result_t r = edn_read(inputs[i], 0);
        assert_int_eq(r.error, EDN_OK);
        assert_int_eq(edn_type(r.value), EDN_TYPE_TAGGED);
        edn_free(r.value);
    }
}

/* --- surrogate codepoints are not characters --- */

TEST(character_surrogate_is_rejected) {
    assert(read_fails("\\uD800", EDN_ERROR_INVALID_CHARACTER));
    assert(read_fails("\\uDFFF", EDN_ERROR_INVALID_CHARACTER));
    assert(read_fails("\\udabc", EDN_ERROR_INVALID_CHARACTER));
    assert(read_fails("[\\uDC00]", EDN_ERROR_INVALID_CHARACTER));
}

TEST(character_next_to_surrogate_range_reads) {
    edn_result_t r = edn_read("[\\uD7FF \\uE000]", 0);
    assert_int_eq(r.error, EDN_OK);
    uint32_t cp = 0;
    assert(edn_character_get(edn_vector_get(r.value, 0), &cp));
    assert_uint_eq(cp, 0xD7FF);
    assert(edn_character_get(edn_vector_get(r.value, 1), &cp));
    assert_uint_eq(cp, 0xE000);
    edn_free(r.value);
}

/* --- the emitter agrees with the reader --- */

TEST(emit_accepts_hash_inside_identifier) {
    capture_t sym = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_symbol, "a#", &sym), 0);
    assert_str_eq(sym.buf, "a#");

    capture_t kw = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_keyword, "kw#kw", &kw), 0);
    assert_str_eq(kw.buf, ":kw#kw");
}

TEST(emit_rejects_symbol_starting_with_hash) {
    capture_t c = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_symbol, "#foo", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_tag, "#foo", &c), -EDN_ERROR_INVALID_ARGUMENT);
}

TEST(emit_rejects_invalid_constituent) {
    capture_t c = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_symbol, "a~b", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_symbol, "@a", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_keyword, "a`b", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_tag, "a~b", &c), -EDN_ERROR_INVALID_ARGUMENT);
}

TEST(emit_rejects_tag_not_starting_with_alphabetic_character) {
    capture_t c = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_tag, "!x", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_tag, "+x", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_tag, "<x", &c), -EDN_ERROR_INVALID_ARGUMENT);
    assert_int_eq(emit_name(edn_emit_tag, "_x/y", &c), -EDN_ERROR_INVALID_ARGUMENT);
}

TEST(emit_accepts_tag_starting_with_letter) {
    capture_t c = {{0}, 0};
    assert_int_eq(emit_name(edn_emit_tag, "inst", &c), 0);
    assert_int_eq(emit_name(edn_emit_tag, "my.ns/tag", &c), 0);
    assert_int_eq(emit_name(edn_emit_tag, "\xC3\xBC", &c), 0);
}

TEST(write_round_trips_hash_inside_identifier) {
    edn_result_t r = edn_read("[a# :kw#kw]", 0);
    assert_int_eq(r.error, EDN_OK);
    char* out = edn_write_string(r.value, NULL, NULL);
    assert(out != NULL);
    assert_str_eq(out, "[a# :kw#kw]");
    free(out);
    edn_free(r.value);
}

int main(void) {
    printf("Running token strictness tests...\n");

    RUN_TEST(hash_inside_symbol);
    RUN_TEST(hash_inside_keyword);
    RUN_TEST(hash_inside_symbol_does_not_split_collection_element);
    RUN_TEST(hash_inside_identifier_at_every_position);
    RUN_TEST(hash_still_dispatches_at_token_start);
    RUN_TEST(hash_does_not_terminate_number);
    RUN_TEST(hash_does_not_terminate_character);

    RUN_TEST(invalid_constituent_in_symbol);
    RUN_TEST(invalid_leading_character_in_symbol);
    RUN_TEST(invalid_constituent_in_keyword);
    RUN_TEST(invalid_constituent_in_tag);
    RUN_TEST(invalid_constituent_in_identifier_at_every_position);
    RUN_TEST(invalid_constituent_does_not_terminate_number_or_character);
    RUN_TEST(invalid_constituents_are_valid_character_literals);

    RUN_TEST(del_inside_symbol_and_keyword);
    RUN_TEST(del_does_not_split_collection_element);
    RUN_TEST(del_inside_tag);
    RUN_TEST(del_does_not_terminate_other_tokens);
    RUN_TEST(del_is_a_character_literal);
    RUN_TEST(emit_accepts_del_inside_identifier);

    RUN_TEST(identifier_scan_agrees_with_delimiter_table_at_every_position);

    RUN_TEST(symbolic_value_requires_delimiter);
    RUN_TEST(symbolic_value_before_closing_delimiter);

    RUN_TEST(string_unsupported_escape_fails_at_read);
    RUN_TEST(string_truncated_unicode_escape_fails_at_read);
    RUN_TEST(string_invalid_escape_fails_in_discarded_form);
    RUN_TEST(string_invalid_escape_error_range);
    RUN_TEST(string_reports_first_invalid_escape);
    RUN_TEST(string_standard_escapes_still_read);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    RUN_TEST(string_unicode_escape_reads_with_clojure_extension);
    RUN_TEST(string_surrogate_escape_fails_at_read);
#else
    RUN_TEST(string_unicode_escape_fails_without_clojure_extension);
#endif

    RUN_TEST(tag_must_start_with_alphabetic_character);
    RUN_TEST(tag_starting_with_letter_reads);

    RUN_TEST(character_surrogate_is_rejected);
    RUN_TEST(character_next_to_surrogate_range_reads);

    RUN_TEST(emit_accepts_hash_inside_identifier);
    RUN_TEST(emit_rejects_symbol_starting_with_hash);
    RUN_TEST(emit_rejects_invalid_constituent);
    RUN_TEST(emit_rejects_tag_not_starting_with_alphabetic_character);
    RUN_TEST(emit_accepts_tag_starting_with_letter);
    RUN_TEST(write_round_trips_hash_inside_identifier);

    TEST_SUMMARY("token strictness");
}
