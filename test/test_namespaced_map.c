/**
 * Test: Namespaced map syntax (#:ns{...})
 * 
 * This is a Clojure extension to EDN, not part of the official spec.
 * Requires EDN_ENABLE_CLOJURE_EXTENSION compilation flag.
 */

#include <string.h>

#include "../include/edn.h"
#include "test_framework.h"

#ifdef EDN_ENABLE_CLOJURE_EXTENSION

TEST(rewritten_keys_keep_source_and_metadata) {
    const char* input = "#:ns{:id 1 :_/age 2 ^:k sym 3 ^:k _/s 4 :x/y 5}";
    const char* keys[] = {":id", ":_/age", "^:k sym", "^:k _/s", ":x/y"};
    edn_result_t r = edn_read_document(input, 0);
    assert(r.error == EDN_OK);
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const edn_value_t* key = edn_map_get_key(r.value, i);
        size_t start, end;
        assert(edn_source_position(key, &start, &end));
        assert_uint_eq(start, strstr(input, keys[i]) - input);
        assert_uint_eq(end - start, strlen(keys[i]));
        if (keys[i][0] == '^')
            assert(edn_map_get_keyword(edn_value_meta(key), "k"));
    }
    edn_free(r.value);
}

TEST(basic_namespaced_map) {
    /* #:foo{:x 1 :y 2} should be equivalent to {:foo/x 1 :foo/y 2} */
    edn_result_t result = edn_read("#:foo{:x 1 :y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Check first key has namespace */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    assert(edn_type(key1) == EDN_TYPE_KEYWORD);

    const char* ns1;
    size_t ns1_len;
    const char* name1;
    size_t name1_len;
    assert_true(edn_keyword_get(key1, &ns1, &ns1_len, &name1, &name1_len));
    assert(ns1 != NULL);
    assert_uint_eq(ns1_len, 3);
    assert(strncmp(ns1, "foo", 3) == 0);
    assert_uint_eq(name1_len, 1);
    assert(strncmp(name1, "x", 1) == 0);

    /* Check second key has namespace */
    edn_value_t* key2 = edn_map_get_key(result.value, 1);
    assert(edn_type(key2) == EDN_TYPE_KEYWORD);

    const char* ns2;
    size_t ns2_len;
    const char* name2;
    size_t name2_len;
    assert_true(edn_keyword_get(key2, &ns2, &ns2_len, &name2, &name2_len));
    assert(ns2 != NULL);
    assert_uint_eq(ns2_len, 3);
    assert(strncmp(ns2, "foo", 3) == 0);
    assert_uint_eq(name2_len, 1);
    assert(strncmp(name2, "y", 1) == 0);

    /* Check values */
    edn_value_t* val1 = edn_map_get_value(result.value, 0);
    int64_t num1;
    assert_true(edn_int64_get(val1, &num1));
    assert_int_eq(num1, 1);

    edn_value_t* val2 = edn_map_get_value(result.value, 1);
    int64_t num2;
    assert_true(edn_int64_get(val2, &num2));
    assert_int_eq(num2, 2);

    edn_free(result.value);
}

TEST(namespaced_map_with_already_namespaced_keys) {
    /* #:foo{:x 1 :bar/y 2} should be {:foo/x 1 :bar/y 2} */
    /* Keys with existing namespace should not be transformed */
    edn_result_t result = edn_read("#:foo{:x 1 :bar/y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Find key :foo/x */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    const char* ns1;
    size_t ns1_len;
    const char* name1;
    size_t name1_len;
    assert_true(edn_keyword_get(key1, &ns1, &ns1_len, &name1, &name1_len));

    if (name1_len == 1 && strncmp(name1, "x", 1) == 0) {
        /* This is :foo/x */
        assert(ns1 != NULL);
        assert_uint_eq(ns1_len, 3);
        assert(strncmp(ns1, "foo", 3) == 0);

        /* Check the other key is :bar/y */
        edn_value_t* key2 = edn_map_get_key(result.value, 1);
        const char* ns2;
        size_t ns2_len;
        const char* name2;
        size_t name2_len;
        assert_true(edn_keyword_get(key2, &ns2, &ns2_len, &name2, &name2_len));
        assert(ns2 != NULL);
        assert_uint_eq(ns2_len, 3);
        assert(strncmp(ns2, "bar", 3) == 0);
        assert_uint_eq(name2_len, 1);
        assert(strncmp(name2, "y", 1) == 0);
    } else {
        /* This is :bar/y */
        assert(ns1 != NULL);
        assert_uint_eq(ns1_len, 3);
        assert(strncmp(ns1, "bar", 3) == 0);
        assert_uint_eq(name1_len, 1);
        assert(strncmp(name1, "y", 1) == 0);

        /* Check the other key is :foo/x */
        edn_value_t* key2 = edn_map_get_key(result.value, 1);
        const char* ns2;
        size_t ns2_len;
        const char* name2;
        size_t name2_len;
        assert_true(edn_keyword_get(key2, &ns2, &ns2_len, &name2, &name2_len));
        assert(ns2 != NULL);
        assert_uint_eq(ns2_len, 3);
        assert(strncmp(ns2, "foo", 3) == 0);
        assert_uint_eq(name2_len, 1);
        assert(strncmp(name2, "x", 1) == 0);
    }

    edn_free(result.value);
}

TEST(namespaced_map_with_non_keyword_keys) {
    /* #:foo{"x" 1 :y 2} should be {"x" 1 :foo/y 2} */
    /* Non-keyword keys should not be transformed */
    edn_result_t result = edn_read("#:foo{\"x\" 1 :y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Find string key */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    if (edn_type(key1) == EDN_TYPE_STRING) {
        size_t len;
        const char* str = edn_string_get(key1, &len);
        assert(str != NULL);
        assert_uint_eq(len, 1);
        assert(strncmp(str, "x", 1) == 0);

        /* Check the keyword key was transformed */
        edn_value_t* key2 = edn_map_get_key(result.value, 1);
        assert(edn_type(key2) == EDN_TYPE_KEYWORD);
        const char* ns2;
        size_t ns2_len;
        const char* name2;
        size_t name2_len;
        assert_true(edn_keyword_get(key2, &ns2, &ns2_len, &name2, &name2_len));
        assert(ns2 != NULL);
        assert_uint_eq(ns2_len, 3);
        assert(strncmp(ns2, "foo", 3) == 0);
        assert_uint_eq(name2_len, 1);
        assert(strncmp(name2, "y", 1) == 0);
    } else {
        /* This is the keyword */
        assert(edn_type(key1) == EDN_TYPE_KEYWORD);
        const char* ns1;
        size_t ns1_len;
        const char* name1;
        size_t name1_len;
        assert_true(edn_keyword_get(key1, &ns1, &ns1_len, &name1, &name1_len));
        assert(ns1 != NULL);
        assert_uint_eq(ns1_len, 3);
        assert(strncmp(ns1, "foo", 3) == 0);
        assert_uint_eq(name1_len, 1);
        assert(strncmp(name1, "y", 1) == 0);

        /* Check the string key was not transformed */
        edn_value_t* key2 = edn_map_get_key(result.value, 1);
        assert(edn_type(key2) == EDN_TYPE_STRING);
        size_t len;
        const char* str = edn_string_get(key2, &len);
        assert(str != NULL);
        assert_uint_eq(len, 1);
        assert(strncmp(str, "x", 1) == 0);
    }

    edn_free(result.value);
}

TEST(namespaced_map_empty) {
    edn_result_t result = edn_read("#:foo{}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 0);

    edn_free(result.value);
}

TEST(namespaced_map_whitespace) {
    edn_result_t result = edn_read("#:foo  { :x  1  :y  2 }", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    edn_free(result.value);
}

TEST(namespaced_map_error_namespace_not_keyword) {
    edn_result_t result = edn_read("#:\"foo\"{:x 1}", 0);
    assert(result.error != EDN_OK);
}

TEST(namespaced_map_error_namespace_has_namespace) {
    edn_result_t result = edn_read("#:foo/bar{:x 1}", 0);
    assert(result.error != EDN_OK);
}

TEST(namespaced_map_error_not_followed_by_map) {
    edn_result_t result = edn_read("#:foo[:x 1]", 0);
    assert(result.error != EDN_OK);
}

TEST(namespaced_map_duplicate_keys) {
    edn_result_t result = edn_read("#:foo{:x 1 :x 2}", 0);
    assert(result.error == EDN_ERROR_DUPLICATE_KEY);
}

TEST(namespaced_map_duplicate_keys_extra) {
    /* After transformation, these become duplicates: :foo/x and :foo/x */
    edn_result_t result = edn_read("#:foo{:x 1 :foo/x 2}", 0);
    assert(result.error == EDN_ERROR_DUPLICATE_KEY);
}

TEST(namespaced_map_with_symbol_keys) {
    /* #:foo{x 1 y 2} should be {foo/x 1 foo/y 2} */
    /* Symbol keys without namespace should be transformed */
    edn_result_t result = edn_read("#:foo{x 1 y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Check first key has namespace */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    assert(edn_type(key1) == EDN_TYPE_SYMBOL);

    const char* ns1;
    size_t ns1_len;
    const char* name1;
    size_t name1_len;
    assert_true(edn_symbol_get(key1, &ns1, &ns1_len, &name1, &name1_len));
    assert(ns1 != NULL);
    assert_uint_eq(ns1_len, 3);
    assert(strncmp(ns1, "foo", 3) == 0);
    assert_uint_eq(name1_len, 1);
    assert(strncmp(name1, "x", 1) == 0 || strncmp(name1, "y", 1) == 0);

    /* Check second key has namespace */
    edn_value_t* key2 = edn_map_get_key(result.value, 1);
    assert(edn_type(key2) == EDN_TYPE_SYMBOL);

    const char* ns2;
    size_t ns2_len;
    const char* name2;
    size_t name2_len;
    assert_true(edn_symbol_get(key2, &ns2, &ns2_len, &name2, &name2_len));
    assert(ns2 != NULL);
    assert_uint_eq(ns2_len, 3);
    assert(strncmp(ns2, "foo", 3) == 0);
    assert_uint_eq(name2_len, 1);
    assert(strncmp(name2, "x", 1) == 0 || strncmp(name2, "y", 1) == 0);

    /* Ensure keys are different */
    assert(strncmp(name1, name2, 1) != 0);

    /* Check values */
    edn_value_t* val1 = edn_map_get_value(result.value, 0);
    int64_t num1;
    assert_true(edn_int64_get(val1, &num1));
    assert(num1 == 1 || num1 == 2);

    edn_value_t* val2 = edn_map_get_value(result.value, 1);
    int64_t num2;
    assert_true(edn_int64_get(val2, &num2));
    assert(num2 == 1 || num2 == 2);

    edn_free(result.value);
}

TEST(namespaced_map_with_mixed_symbol_keyword_keys) {
    /* #:foo{x 1 :y 2} should be {foo/x 1 :foo/y 2} */
    /* Both symbols and keywords should be namespaced */
    edn_result_t result = edn_read("#:foo{x 1 :y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Check we have one symbol and one keyword */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    edn_value_t* key2 = edn_map_get_key(result.value, 1);

    bool has_symbol = false;
    bool has_keyword = false;

    if (edn_type(key1) == EDN_TYPE_SYMBOL) {
        has_symbol = true;
        const char* ns;
        size_t ns_len;
        const char* name;
        size_t name_len;
        assert_true(edn_symbol_get(key1, &ns, &ns_len, &name, &name_len));
        assert(ns != NULL);
        assert_uint_eq(ns_len, 3);
        assert(strncmp(ns, "foo", 3) == 0);
        assert_uint_eq(name_len, 1);
        assert(strncmp(name, "x", 1) == 0);
    } else if (edn_type(key1) == EDN_TYPE_KEYWORD) {
        has_keyword = true;
        const char* ns;
        size_t ns_len;
        const char* name;
        size_t name_len;
        assert_true(edn_keyword_get(key1, &ns, &ns_len, &name, &name_len));
        assert(ns != NULL);
        assert_uint_eq(ns_len, 3);
        assert(strncmp(ns, "foo", 3) == 0);
        assert_uint_eq(name_len, 1);
        assert(strncmp(name, "y", 1) == 0);
    }

    if (edn_type(key2) == EDN_TYPE_SYMBOL) {
        has_symbol = true;
        const char* ns;
        size_t ns_len;
        const char* name;
        size_t name_len;
        assert_true(edn_symbol_get(key2, &ns, &ns_len, &name, &name_len));
        assert(ns != NULL);
        assert_uint_eq(ns_len, 3);
        assert(strncmp(ns, "foo", 3) == 0);
        assert_uint_eq(name_len, 1);
        assert(strncmp(name, "x", 1) == 0);
    } else if (edn_type(key2) == EDN_TYPE_KEYWORD) {
        has_keyword = true;
        const char* ns;
        size_t ns_len;
        const char* name;
        size_t name_len;
        assert_true(edn_keyword_get(key2, &ns, &ns_len, &name, &name_len));
        assert(ns != NULL);
        assert_uint_eq(ns_len, 3);
        assert(strncmp(ns, "foo", 3) == 0);
        assert_uint_eq(name_len, 1);
        assert(strncmp(name, "y", 1) == 0);
    }

    assert_true(has_symbol && has_keyword);

    edn_free(result.value);
}

TEST(namespaced_map_with_already_namespaced_symbol_keys) {
    /* #:foo{x 1 bar/y 2} should be {foo/x 1 bar/y 2} */
    /* Symbols with existing namespace should not be transformed */
    edn_result_t result = edn_read("#:foo{x 1 bar/y 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    /* Find keys */
    edn_value_t* key1 = edn_map_get_key(result.value, 0);
    edn_value_t* key2 = edn_map_get_key(result.value, 1);

    assert(edn_type(key1) == EDN_TYPE_SYMBOL);
    assert(edn_type(key2) == EDN_TYPE_SYMBOL);

    const char* ns1;
    size_t ns1_len;
    const char* name1;
    size_t name1_len;
    assert_true(edn_symbol_get(key1, &ns1, &ns1_len, &name1, &name1_len));

    const char* ns2;
    size_t ns2_len;
    const char* name2;
    size_t name2_len;
    assert_true(edn_symbol_get(key2, &ns2, &ns2_len, &name2, &name2_len));

    /* One should be foo/x and the other bar/y */
    bool found_foo_x = false;
    bool found_bar_y = false;

    if (name1_len == 1 && strncmp(name1, "x", 1) == 0) {
        assert(ns1 != NULL);
        assert_uint_eq(ns1_len, 3);
        assert(strncmp(ns1, "foo", 3) == 0);
        found_foo_x = true;
    } else if (name1_len == 1 && strncmp(name1, "y", 1) == 0) {
        assert(ns1 != NULL);
        assert_uint_eq(ns1_len, 3);
        assert(strncmp(ns1, "bar", 3) == 0);
        found_bar_y = true;
    }

    if (name2_len == 1 && strncmp(name2, "x", 1) == 0) {
        assert(ns2 != NULL);
        assert_uint_eq(ns2_len, 3);
        assert(strncmp(ns2, "foo", 3) == 0);
        found_foo_x = true;
    } else if (name2_len == 1 && strncmp(name2, "y", 1) == 0) {
        assert(ns2 != NULL);
        assert_uint_eq(ns2_len, 3);
        assert(strncmp(ns2, "bar", 3) == 0);
        found_bar_y = true;
    }

    assert_true(found_foo_x && found_bar_y);

    edn_free(result.value);
}

TEST(namespaced_map_underscore_strips_namespace) {
    /* #:foo{:_/a 1 _/b 2 :c 3 d 4} should be {:a 1 b 2 :foo/c 3 foo/d 4} */
    /* Keys with "_" namespace should have namespace stripped */
    /* Keys without namespace should get the map's namespace */
    edn_result_t result = edn_read("#:foo{:_/a 1 _/b 2 :c 3 d 4}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 4);

    bool found_keyword_a_no_ns = false;  /* :a (was :_/a) */
    bool found_symbol_b_no_ns = false;   /* b (was _/b) */
    bool found_keyword_c_foo_ns = false; /* :foo/c (was :c) */
    bool found_symbol_d_foo_ns = false;  /* foo/d (was d) */

    for (size_t i = 0; i < 4; i++) {
        edn_value_t* key = edn_map_get_key(result.value, i);
        edn_value_t* val = edn_map_get_value(result.value, i);

        int64_t num;
        assert_true(edn_int64_get(val, &num));

        if (edn_type(key) == EDN_TYPE_KEYWORD) {
            const char* ns;
            size_t ns_len;
            const char* name;
            size_t name_len;
            assert_true(edn_keyword_get(key, &ns, &ns_len, &name, &name_len));

            if (name_len == 1 && strncmp(name, "a", 1) == 0) {
                /* :a - should have no namespace (was :_/a) */
                assert_ptr_eq(ns, NULL);
                assert_uint_eq(ns_len, 0);
                assert_int_eq(num, 1);
                found_keyword_a_no_ns = true;
            } else if (name_len == 1 && strncmp(name, "c", 1) == 0) {
                /* :foo/c - should have foo namespace (was :c) */
                assert(ns != NULL);
                assert_uint_eq(ns_len, 3);
                assert(strncmp(ns, "foo", 3) == 0);
                assert_int_eq(num, 3);
                found_keyword_c_foo_ns = true;
            }
        } else if (edn_type(key) == EDN_TYPE_SYMBOL) {
            const char* ns;
            size_t ns_len;
            const char* name;
            size_t name_len;
            assert_true(edn_symbol_get(key, &ns, &ns_len, &name, &name_len));

            if (name_len == 1 && strncmp(name, "b", 1) == 0) {
                /* b - should have no namespace (was _/b) */
                assert_ptr_eq(ns, NULL);
                assert_uint_eq(ns_len, 0);
                assert_int_eq(num, 2);
                found_symbol_b_no_ns = true;
            } else if (name_len == 1 && strncmp(name, "d", 1) == 0) {
                /* foo/d - should have foo namespace (was d) */
                assert(ns != NULL);
                assert_uint_eq(ns_len, 3);
                assert(strncmp(ns, "foo", 3) == 0);
                assert_int_eq(num, 4);
                found_symbol_d_foo_ns = true;
            }
        }
    }

    assert_true(found_keyword_a_no_ns);
    assert_true(found_symbol_b_no_ns);
    assert_true(found_keyword_c_foo_ns);
    assert_true(found_symbol_d_foo_ns);

    edn_free(result.value);
}

TEST(namespaced_map_underscore_only_single_char) {
    /* #:foo{:__/a 1 :_x/b 2} should keep namespaces "__" and "_x" */
    /* Only exactly "_" namespace should be stripped */
    edn_result_t result = edn_read("#:foo{:__/a 1 :_x/b 2}", 0);
    assert(result.error == EDN_OK);
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_MAP);
    assert_uint_eq(edn_map_count(result.value), 2);

    for (size_t i = 0; i < 2; i++) {
        edn_value_t* key = edn_map_get_key(result.value, i);
        assert(edn_type(key) == EDN_TYPE_KEYWORD);

        const char* ns;
        size_t ns_len;
        const char* name;
        size_t name_len;
        assert_true(edn_keyword_get(key, &ns, &ns_len, &name, &name_len));

        /* Both keys should retain their namespace (not stripped) */
        assert(ns != NULL);

        if (name_len == 1 && strncmp(name, "a", 1) == 0) {
            /* :__/a - namespace should be "__" */
            assert_uint_eq(ns_len, 2);
            assert(strncmp(ns, "__", 2) == 0);
        } else if (name_len == 1 && strncmp(name, "b", 1) == 0) {
            /* :_x/b - namespace should be "_x" */
            assert_uint_eq(ns_len, 2);
            assert(strncmp(ns, "_x", 2) == 0);
        }
    }

    edn_free(result.value);
}

#else /* EDN_ENABLE_CLOJURE_EXTENSION */

/* Test that namespaced map syntax fails when disabled */
TEST(namespaced_map_syntax_disabled) {
    edn_result_t result = edn_read("#:foo{:x 1}", 0);
    assert(result.error != EDN_OK);
    assert_ptr_eq(result.value, NULL);
    assert(result.error == EDN_ERROR_INVALID_SYNTAX);
    assert(strstr(result.error_message, "symbol") != NULL);
}

#endif /* !EDN_ENABLE_CLOJURE_EXTENSION */

int main(void) {
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    printf("Running namespaced map tests:\n");

    RUN_TEST(rewritten_keys_keep_source_and_metadata);
    RUN_TEST(basic_namespaced_map);
    RUN_TEST(namespaced_map_with_already_namespaced_keys);
    RUN_TEST(namespaced_map_with_non_keyword_keys);
    RUN_TEST(namespaced_map_empty);
    RUN_TEST(namespaced_map_whitespace);
    RUN_TEST(namespaced_map_error_namespace_not_keyword);
    RUN_TEST(namespaced_map_error_namespace_has_namespace);
    RUN_TEST(namespaced_map_error_not_followed_by_map);
    RUN_TEST(namespaced_map_duplicate_keys);
    RUN_TEST(namespaced_map_duplicate_keys_extra);
    RUN_TEST(namespaced_map_with_symbol_keys);
    RUN_TEST(namespaced_map_with_mixed_symbol_keyword_keys);
    RUN_TEST(namespaced_map_with_already_namespaced_symbol_keys);
    RUN_TEST(namespaced_map_underscore_strips_namespace);
    RUN_TEST(namespaced_map_underscore_only_single_char);

    TEST_SUMMARY("namespaced map");
#else
    printf("Namespaced map syntax is disabled (EDN_ENABLE_CLOJURE_EXTENSION not defined)\n");
    printf("Running disabled feature tests:\n");

    RUN_TEST(namespaced_map_syntax_disabled);

    TEST_SUMMARY("namespaced map (disabled)");
#endif
}
