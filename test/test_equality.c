/**
 * Test value equality and comparison functions
 */

#include <string.h>

#include "../include/edn.h"
#include "../src/edn_internal.h"
#include "test_framework.h"

/* Helper function to create values for testing */
static edn_value_t* parse_helper(const char* input) {
    edn_result_t result = edn_read(input, 0);
    if (result.error != EDN_OK) {
        return NULL;
    }
    return result.value;
}

/* Nil equality */
TEST(equal_nil) {
    edn_value_t* a = parse_helper("nil");
    edn_value_t* b = parse_helper("nil");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));
    assert(edn_value_equal(a, a)); /* Self-equality */

    edn_free(a);
    edn_free(b);
}

/* Boolean equality */
TEST(equal_bool_true) {
    edn_value_t* a = parse_helper("true");
    edn_value_t* b = parse_helper("true");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_bool_false) {
    edn_value_t* a = parse_helper("false");
    edn_value_t* b = parse_helper("false");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_bool) {
    edn_value_t* a = parse_helper("true");
    edn_value_t* b = parse_helper("false");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Integer equality */
TEST(equal_int) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("42");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_int) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("43");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_negative_int) {
    edn_value_t* a = parse_helper("-123");
    edn_value_t* b = parse_helper("-123");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Float equality */
TEST(equal_float) {
    edn_value_t* a = parse_helper("3.14");
    edn_value_t* b = parse_helper("3.14");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_float) {
    edn_value_t* a = parse_helper("3.14");
    edn_value_t* b = parse_helper("3.15");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_nan) {
    edn_value_t* a = parse_helper("##NaN");
    edn_value_t* b = parse_helper("##NaN");

    assert(a != NULL);
    assert(b != NULL);
    /* NaN == NaN in EDN semantics */
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_infinity) {
    edn_value_t* a = parse_helper("##Inf");
    edn_value_t* b = parse_helper("##Inf");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_inf_neg_inf) {
    edn_value_t* a = parse_helper("##Inf");
    edn_value_t* b = parse_helper("##-Inf");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Character equality */
TEST(equal_character) {
    edn_value_t* a = parse_helper("\\a");
    edn_value_t* b = parse_helper("\\a");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_character) {
    edn_value_t* a = parse_helper("\\a");
    edn_value_t* b = parse_helper("\\b");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_unicode_character) {
    edn_value_t* a = parse_helper("\\u03B1");
    edn_value_t* b = parse_helper("\\u03B1");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* String equality */
TEST(equal_string) {
    edn_value_t* a = parse_helper("\"hello\"");
    edn_value_t* b = parse_helper("\"hello\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_string) {
    edn_value_t* a = parse_helper("\"hello\"");
    edn_value_t* b = parse_helper("\"world\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_string_with_escapes) {
    edn_value_t* a = parse_helper("\"hello\\nworld\"");
    edn_value_t* b = parse_helper("\"hello\\nworld\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_empty_string) {
    edn_value_t* a = parse_helper("\"\"");
    edn_value_t* b = parse_helper("\"\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Symbol equality */
TEST(equal_symbol) {
    edn_value_t* a = parse_helper("foo");
    edn_value_t* b = parse_helper("foo");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_symbol) {
    edn_value_t* a = parse_helper("foo");
    edn_value_t* b = parse_helper("bar");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_symbol_with_namespace) {
    edn_value_t* a = parse_helper("ns/foo");
    edn_value_t* b = parse_helper("ns/foo");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_symbol_different_namespace) {
    edn_value_t* a = parse_helper("ns1/foo");
    edn_value_t* b = parse_helper("ns2/foo");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Keyword equality */
TEST(equal_keyword) {
    edn_value_t* a = parse_helper(":foo");
    edn_value_t* b = parse_helper(":foo");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_keyword) {
    edn_value_t* a = parse_helper(":foo");
    edn_value_t* b = parse_helper(":bar");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_keyword_with_namespace) {
    edn_value_t* a = parse_helper(":ns/foo");
    edn_value_t* b = parse_helper(":ns/foo");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Type mismatch */
TEST(not_equal_different_types) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("\"42\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_int_float) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("42.0");

    assert(a != NULL);
    assert(b != NULL);
    /* Different types, not equal even if numerically same */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* NULL checks */
TEST(equal_null_null) {
    assert(edn_value_equal(NULL, NULL));
}

TEST(not_equal_value_null) {
    edn_value_t* a = parse_helper("42");

    assert(a != NULL);
    assert(!edn_value_equal(a, NULL));
    assert(!edn_value_equal(NULL, a));

    edn_free(a);
}

/* Comparison function tests */
TEST(compare_same_values) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("42");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_compare(&a, &b) == 0);

    edn_free(a);
    edn_free(b);
}

TEST(compare_different_ints) {
    edn_value_t* a = parse_helper("10");
    edn_value_t* b = parse_helper("20");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_compare(&a, &b) < 0);
    assert(edn_value_compare(&b, &a) > 0);

    edn_free(a);
    edn_free(b);
}

TEST(compare_strings) {
    edn_value_t* a = parse_helper("\"apple\"");
    edn_value_t* b = parse_helper("\"banana\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_compare(&a, &b) < 0);
    assert(edn_value_compare(&b, &a) > 0);

    edn_free(a);
    edn_free(b);
}

/* Hash function tests */
TEST(sequence_equality_after_hashing) {
    const char* pairs[][2] = {
        {"(1)", "[1]"},
        {"()", "[]"},
        {"([1] (2 3))", "[(1) [2 3]]"},
        {"#{(1) (2)}", "#{[2] [1]}"},
        {"{(1) (2)}", "{[1] [2]}"},
        {"#tag (1)", "#tag [1]"},
    };

    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        edn_value_t* a = parse_helper(pairs[i][0]);
        edn_value_t* b = parse_helper(pairs[i][1]);
        assert(a != NULL && b != NULL);

        bool equal_before = edn_value_equal(a, b) && edn_value_equal(b, a);
        uint64_t hash_a = edn_value_hash(a);
        bool equal_one_cached = edn_value_equal(a, b) && edn_value_equal(b, a);
        uint64_t hash_b = edn_value_hash(b);
        bool equal_both_cached = edn_value_equal(a, b) && edn_value_equal(b, a);
        bool hashes_stable = edn_value_hash(a) == hash_a && edn_value_hash(b) == hash_b;
        edn_free(a);
        edn_free(b);

        assert(equal_before);
        assert(equal_one_cached);
        assert(equal_both_cached);
        assert_uint_eq(hash_a, hash_b);
        assert(hashes_stable);
    }
}

TEST(index_fingerprint_collision) {
    edn_result_t map = edn_read("{0 :zero 1 :one 2 :two 3 :three 4 :four 5 :five 6 :six "
                                "7 :seven 8 :eight 9 :nine 10 :ten 11 :eleven 12 :twelve "
                                "13 :thirteen 14 :fourteen 15 :fifteen 16 :sixteen}",
                                0);
    edn_result_t missing = edn_read("17", 0);
    assert(map.value && missing.value);
    edn_value_t* key = edn_map_get_key(map.value, 16);
    missing.value->cached_hash = key->cached_hash;
    assert(!edn_value_equal(key, missing.value));
    assert(!edn_map_contains_key(map.value, missing.value));
    edn_free(missing.value);
    edn_free(map.value);
}

TEST(sequence_lookup_after_hashing) {
    const char* sets[] = {"#{(1)}", "#{[1]}"};
    const char* maps[] = {"{(1) :found}", "{[1] :found}"};
    const char* keys[] = {"[1]", "(1)"};

    for (size_t i = 0; i < 2; i++) {
        edn_value_t* set = parse_helper(sets[i]);
        edn_value_t* map = parse_helper(maps[i]);
        edn_value_t* key = parse_helper(keys[i]);
        assert(set != NULL && map != NULL && key != NULL);

        edn_value_hash(edn_set_get(set, 0));
        edn_value_hash(edn_map_get_key(map, 0));
        edn_value_hash(key);
        bool set_contains = edn_set_contains(set, key);
        bool map_contains = edn_map_contains_key(map, key);
        bool map_lookup = edn_map_lookup(map, key) == edn_map_get_value(map, 0);
        edn_free(set);
        edn_free(map);
        edn_free(key);

        assert(set_contains);
        assert(map_contains);
        assert(map_lookup);
    }
}

TEST(hash_equal_values_same_hash) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("42");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

TEST(hash_different_values_different_hash) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("43");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    /* Different values should (usually) have different hashes */
    /* Note: hash collisions are possible, but very unlikely for these values */
    assert(hash_a != hash_b);

    edn_free(a);
    edn_free(b);
}

TEST(hash_nan_deterministic) {
    edn_value_t* a = parse_helper("##NaN");
    edn_value_t* b = parse_helper("##NaN");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    /* NaN values should have same hash */
    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

TEST(hash_null) {
    uint64_t hash = edn_value_hash(NULL);
    /* Should not crash and return some value */
    (void) hash;
}

/* Set order-independence tests */
TEST(equal_set_same_order) {
    edn_value_t* a = parse_helper("#{1 2 3}");
    edn_value_t* b = parse_helper("#{1 2 3}");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_set_different_order) {
    edn_value_t* a = parse_helper("#{1 2 3}");
    edn_value_t* b = parse_helper("#{3 2 1}");

    assert(a != NULL);
    assert(b != NULL);
    /* Sets are order-independent: #{1 2 3} == #{3 2 1} */
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_set_different_elements) {
    edn_value_t* a = parse_helper("#{1 2 3}");
    edn_value_t* b = parse_helper("#{1 2 4}");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(hash_set_order_independent) {
    edn_value_t* a = parse_helper("#{1 2 3}");
    edn_value_t* b = parse_helper("#{3 2 1}");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    /* Order-independent sets should have same hash */
    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

/* List equality - order matters */
TEST(equal_list_same_order) {
    edn_value_t* a = parse_helper("(1 2 3)");
    edn_value_t* b = parse_helper("(1 2 3)");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_list_different_order) {
    edn_value_t* a = parse_helper("(1 2 3)");
    edn_value_t* b = parse_helper("(3 2 1)");

    assert(a != NULL);
    assert(b != NULL);
    /* Lists are order-dependent: (1 2 3) != (3 2 1) */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_list_different_length) {
    edn_value_t* a = parse_helper("(1 2 3)");
    edn_value_t* b = parse_helper("(1 2)");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_empty_lists) {
    edn_value_t* a = parse_helper("()");
    edn_value_t* b = parse_helper("()");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Vector equality - order matters */
TEST(equal_vector_same_order) {
    edn_value_t* a = parse_helper("[1 2 3]");
    edn_value_t* b = parse_helper("[1 2 3]");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_vector_different_order) {
    edn_value_t* a = parse_helper("[1 2 3]");
    edn_value_t* b = parse_helper("[3 2 1]");

    assert(a != NULL);
    assert(b != NULL);
    /* Vectors are order-dependent: [1 2 3] != [3 2 1] */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_empty_vectors) {
    edn_value_t* a = parse_helper("[]");
    edn_value_t* b = parse_helper("[]");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_list_vs_vector) {
    edn_value_t* a = parse_helper("(1 2 3)");
    edn_value_t* b = parse_helper("[1 2 3]");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_list_vs_vector) {
    edn_value_t* a = parse_helper("(3 2 1)");
    edn_value_t* b = parse_helper("[1 2 3]");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_empty_list_vs_vector) {
    edn_value_t* a = parse_helper("()");
    edn_value_t* b = parse_helper("[]");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Map equality - order independent */
TEST(equal_map_same_order) {
    edn_value_t* a = parse_helper("{:a 1 :b 2 :c 3}");
    edn_value_t* b = parse_helper("{:a 1 :b 2 :c 3}");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_map_different_order) {
    edn_value_t* a = parse_helper("{:a 1 :b 2}");
    edn_value_t* b = parse_helper("{:b 2 :a 1}");

    assert(a != NULL);
    assert(b != NULL);
    /* Maps are order-independent */
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_map_different_keys) {
    edn_value_t* a = parse_helper("{:a 1 :b 2}");
    edn_value_t* b = parse_helper("{:a 1 :c 2}");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_map_different_values) {
    edn_value_t* a = parse_helper("{:a 1 :b 2}");
    edn_value_t* b = parse_helper("{:a 1 :b 3}");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_empty_maps) {
    edn_value_t* a = parse_helper("{}");
    edn_value_t* b = parse_helper("{}");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(hash_map_order_independent) {
    edn_value_t* a = parse_helper("{:a 1 :b 2}");
    edn_value_t* b = parse_helper("{:b 2 :a 1}");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    /* Order-independent maps should have same hash */
    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

/* Nested collection equality */
TEST(equal_nested_collections) {
    edn_value_t* a = parse_helper("{:list (1 2) :vec [3 4] :set #{5 6}}");
    edn_value_t* b = parse_helper("{:vec [3 4] :set #{6 5} :list (1 2)}");

    assert(a != NULL);
    assert(b != NULL);
    /* Maps are order-independent, sets are order-independent */
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_nested_different_element) {
    edn_value_t* a = parse_helper("[[1 2] [3 4]]");
    edn_value_t* b = parse_helper("[[1 2] [3 5]]");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Tagged value equality */
TEST(equal_tagged_same_tag_and_value) {
    edn_value_t* a = parse_helper("#inst \"2024-01-01\"");
    edn_value_t* b = parse_helper("#inst \"2024-01-01\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_tagged_different_value) {
    edn_value_t* a = parse_helper("#inst \"2024-01-01\"");
    edn_value_t* b = parse_helper("#inst \"2024-01-02\"");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_tagged_different_tag) {
    edn_value_t* a = parse_helper("#tag1 42");
    edn_value_t* b = parse_helper("#tag2 42");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_tagged_nested_value) {
    edn_value_t* a = parse_helper("#tag [1 2 3]");
    edn_value_t* b = parse_helper("#tag [1 2 3]");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(exact_number_equality) {
    const struct {
        const char* left;
        const char* right;
        bool equal;
    } cases[] = {
        {"0N", "-0N", true},
        {"0N", "0", false},
        {"0N", "0M", false},
        {"-42N", "42N", false},
        {"-0.0M", "0.0M", true},
        {"0.0M", "0.00M", false},
        {"1M", "1.0M", false},
        {"1.0M", "1.00M", false},
        {"1.0e2M", "1.0E+002M", true},
        {"1e-0M", "1M", true},
        {"1e0M", "1E0M", true},
        {"1.0e1M", "10M", true},
        {"1.0e2M", "100M", false},
        {"0.00120M", "1.20E-3M", true},
        {"-0.00120M", "1.20E-3M", false},
        {"-0.00e+1M", "0.0M", true},
        {"100000000000000000000000.1M", "100000000000000000000000.2M", false},
        {"1.2e100000000000000000000M", "12e99999999999999999999M", true},
        {"1.2e-99999999999999999999M", "12e-100000000000000000000M", true},
        {"1e18446744073709551616M", "1M", false},
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        {"1_234.50e+0_1M", "12345.0M", true},
        {"0.0_0M", "0.0M", false},
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        {"1_0/9223372036854775808", "10/9223372036854775808", true},
        {"10/9_223_372_036_854_775_808", "10/9223372036854775808", true},
        {"-9__223_372_036_854_775_809/3", "-9223372036854775809/3", true},
        {"1_0/9223372036854775808", "-10/9223372036854775808", false},
        {"1_0/9223372036854775808", "11/9223372036854775808", false},
        {"1_0/9223372036854775808", "10/9223372036854775809", false},
        {"1_0/9223372036854775808", "20/18446744073709551616", false},
#endif
#endif
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        edn_value_t* a = parse_helper(cases[i].left);
        edn_value_t* b = parse_helper(cases[i].right);
        assert(a && b);
        bool equal = cases[i].equal;
        assert(edn_value_equal(a, b) == equal);
        assert((edn_value_compare(&a, &b) == 0) == equal);
        assert((edn_value_compare(&b, &a) == 0) == equal);
        uint64_t ha = edn_value_hash(a);
        uint64_t hb = edn_value_hash(b);
        if (equal)
            assert_uint_eq(ha, hb);
        assert(edn_value_equal(a, b) == equal);
        edn_free(a);
        edn_free(b);
    }
}

TEST(exact_number_keys) {
    const char* forms[] = {
        "{-0N :integer -0.0M :zero 1.0E+002M :decimal 1.0M :a 1.00M :b}",
        "{-0N :integer -0.0M :zero 1.0E+002M :decimal 1.0M :a 1.00M :b "
        "0 0 1 1 2 2 3 3 4 4 5 5 6 6 7 7 8 8 9 9 10 10 11 11}",
    };
    const char* keys[] = {"0N", "0.0M", "1.0e2M", "1.0M", "1.00M"};
    for (size_t i = 0; i < sizeof(forms) / sizeof(forms[0]); i++) {
        edn_value_t* map = parse_helper(forms[i]);
        assert(map);
        for (size_t j = 0; j < sizeof(keys) / sizeof(keys[0]); j++) {
            edn_value_t* key = parse_helper(keys[j]);
            assert(key);
            assert(edn_map_lookup(map, key) == edn_map_get_value(map, j));
            edn_free(key);
        }
        edn_free(map);
    }
    edn_value_t* set = parse_helper("#{1.0M 1.00M -0N -0.0M 1.0E+002M}");
    assert(set);
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        edn_value_t* key = parse_helper(keys[i]);
        assert(edn_set_contains(set, key));
        edn_free(key);
    }
    char* text = edn_write(set);
    assert_str_eq(text, "#{1.0M 1.00M -0N -0.0M 1.0E+002M}");
    free(text);
    edn_free(set);
}

#if defined(EDN_ENABLE_CLOJURE_EXTENSION) && defined(EDN_ENABLE_EXPERIMENTAL_EXTENSION)
TEST(bigratio_grouped_keys) {
    edn_result_t map =
        edn_read_document("{1_0/9223372036854775808 :a 10/9223372036854775808 :b}", 0);
    assert_int_eq(map.error, EDN_ERROR_DUPLICATE_KEY);

    edn_result_t set = edn_read_document("#{0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 "
                                         "9223372036854775809/3 9_223_372_036_854_775_809/3}",
                                         0);
    assert_int_eq(set.error, EDN_ERROR_DUPLICATE_ELEMENT);

    const char* input = "#{0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 1_0/9_223_372_036_854_775_808}";
    edn_value_t* values = parse_helper(input);
    edn_value_t* key = parse_helper("10/9223372036854775808");
    assert(values && key);
    assert(edn_set_contains(values, key));
    char* text = edn_write(values);
    assert_str_eq(text, input);
    free(text);
    edn_free(key);
    edn_free(values);
}
#endif

/* BigInt equality */
TEST(equal_bigint) {
    edn_value_t* a = parse_helper("99999999999999999999999999999");
    edn_value_t* b = parse_helper("99999999999999999999999999999");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_BIGINT);
    assert(edn_type(b) == EDN_TYPE_BIGINT);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_bigint) {
    edn_value_t* a = parse_helper("99999999999999999999999999999");
    edn_value_t* b = parse_helper("99999999999999999999999999998");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_bigint_vs_int) {
    edn_value_t* a = parse_helper("42");
    edn_value_t* b = parse_helper("99999999999999999999999999999");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_INT);
    assert(edn_type(b) == EDN_TYPE_BIGINT);
    /* Different types, not equal */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* Ratio equality */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
TEST(equal_ratio) {
    edn_value_t* a = parse_helper("22/7");
    edn_value_t* b = parse_helper("22/7");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_RATIO);
    assert(edn_type(b) == EDN_TYPE_RATIO);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_ratio_different_numerator) {
    edn_value_t* a = parse_helper("22/7");
    edn_value_t* b = parse_helper("21/7");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_ratio_different_denominator) {
    edn_value_t* a = parse_helper("22/7");
    edn_value_t* b = parse_helper("22/8");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_ratio_vs_int) {
    /* 10/5 reduces to 2/1 which becomes integer 2, so this test now checks */
    /* that a ratio that doesn't reduce to an integer is not equal to an int */
    edn_value_t* a = parse_helper("5/2"); /* 5/2 stays as ratio */
    edn_value_t* b = parse_helper("2");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_RATIO);
    assert(edn_type(b) == EDN_TYPE_INT);
    /* Different types, not equal even if mathematically similar */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(not_equal_ratio_vs_float) {
    edn_value_t* a = parse_helper("1/2");
    edn_value_t* b = parse_helper("0.5");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_RATIO);
    assert(edn_type(b) == EDN_TYPE_FLOAT);
    /* Different types, not equal even if mathematically equivalent */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(equal_ratio_negative) {
    edn_value_t* a = parse_helper("-3/4");
    edn_value_t* b = parse_helper("-3/4");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(hash_ratio_same_value) {
    edn_value_t* a = parse_helper("22/7");
    edn_value_t* b = parse_helper("22/7");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

TEST(hash_ratio_different_value) {
    edn_value_t* a = parse_helper("22/7");
    edn_value_t* b = parse_helper("1/3");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    /* Different values should (usually) have different hashes */
    assert(hash_a != hash_b);

    edn_free(a);
    edn_free(b);
}

/* BigRatio equality */
TEST(bigratio_equal_same) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("99999999999999999999/3");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_BIGRATIO);
    assert(edn_type(b) == EDN_TYPE_BIGRATIO);
    assert(edn_value_equal(a, b));
    assert(edn_value_equal(a, a)); /* Self-equality */

    edn_free(a);
    edn_free(b);
}

TEST(bigratio_unequal_numerator) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("99999999999999999998/3");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(bigratio_unequal_denominator) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("99999999999999999999/4");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(bigratio_unequal_sign) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("-99999999999999999999/3");

    assert(a != NULL);
    assert(b != NULL);
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

TEST(bigratio_unequal_to_ratio) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("5/3"); /* Irreducible, stays as RATIO */

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_BIGRATIO);
    assert(edn_type(b) == EDN_TYPE_RATIO);
    /* Different types, not equal */
    assert(!edn_value_equal(a, b));

    edn_free(a);
    edn_free(b);
}

/* BigRatio hash */
TEST(bigratio_hash_equal_for_equal_values) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("99999999999999999999/3");

    assert(a != NULL);
    assert(b != NULL);

    uint64_t hash_a = edn_value_hash(a);
    uint64_t hash_b = edn_value_hash(b);

    assert(hash_a == hash_b);

    edn_free(a);
    edn_free(b);
}

TEST(bigratio_in_set_membership) {
    edn_value_t* s = parse_helper("#{99999999999999999999/3}");
    edn_value_t* needle = parse_helper("99999999999999999999/3");
    edn_value_t* miss = parse_helper("99999999999999999999/4");

    assert(s != NULL);
    assert(needle != NULL);
    assert(miss != NULL);
    assert(edn_type(s) == EDN_TYPE_SET);
    assert(edn_type(needle) == EDN_TYPE_BIGRATIO);

    /* Hash + equality together drive set membership. */
    assert(edn_set_contains(s, needle));
    assert(!edn_set_contains(s, miss));

    edn_free(s);
    edn_free(needle);
    edn_free(miss);
}

/* BigRatio / Ratio compare */
TEST(bigratio_compare_reflexive) {
    edn_value_t* a = parse_helper("99999999999999999999/3");

    assert(a != NULL);
    assert(edn_type(a) == EDN_TYPE_BIGRATIO);
    assert(edn_value_compare(&a, &a) == 0);

    edn_free(a);
}

TEST(bigratio_compare_consistent) {
    edn_value_t* a = parse_helper("99999999999999999999/3");
    edn_value_t* b = parse_helper("99999999999999999999/3");
    edn_value_t* c = parse_helper("99999999999999999999/4");

    assert(a != NULL);
    assert(b != NULL);
    assert(c != NULL);

    assert(edn_value_compare(&a, &b) == 0);
    assert(edn_value_compare(&a, &c) != 0);
    /* Antisymmetry: compare(a,c) == -compare(c,a) (in sign). */
    int ac = edn_value_compare(&a, &c);
    int ca = edn_value_compare(&c, &a);
    assert((ac < 0 && ca > 0) || (ac > 0 && ca < 0));

    edn_free(a);
    edn_free(b);
    edn_free(c);
}

TEST(ratio_compare_reflexive) {
    edn_value_t* a = parse_helper("3/4");
    edn_value_t* b = parse_helper("3/4");

    assert(a != NULL);
    assert(b != NULL);
    assert(edn_type(a) == EDN_TYPE_RATIO);
    assert(edn_value_compare(&a, &a) == 0);
    assert(edn_value_compare(&a, &b) == 0);

    edn_free(a);
    edn_free(b);
}
#endif /* EDN_ENABLE_CLOJURE_EXTENSION */

int main(void) {
    printf("Running equality tests...\n");

    /* Nil */
    RUN_TEST(equal_nil);

    /* Boolean */
    RUN_TEST(equal_bool_true);
    RUN_TEST(equal_bool_false);
    RUN_TEST(not_equal_bool);

    /* Integer */
    RUN_TEST(equal_int);
    RUN_TEST(not_equal_int);
    RUN_TEST(equal_negative_int);

    /* Float */
    RUN_TEST(equal_float);
    RUN_TEST(not_equal_float);
    RUN_TEST(equal_nan);
    RUN_TEST(equal_infinity);
    RUN_TEST(not_equal_inf_neg_inf);

    /* Character */
    RUN_TEST(equal_character);
    RUN_TEST(not_equal_character);
    RUN_TEST(equal_unicode_character);

    /* String */
    RUN_TEST(equal_string);
    RUN_TEST(not_equal_string);
    RUN_TEST(equal_string_with_escapes);
    RUN_TEST(equal_empty_string);

    /* Symbol */
    RUN_TEST(equal_symbol);
    RUN_TEST(not_equal_symbol);
    RUN_TEST(equal_symbol_with_namespace);
    RUN_TEST(not_equal_symbol_different_namespace);

    /* Keyword */
    RUN_TEST(equal_keyword);
    RUN_TEST(not_equal_keyword);
    RUN_TEST(equal_keyword_with_namespace);

    /* Type mismatch */
    RUN_TEST(not_equal_different_types);
    RUN_TEST(not_equal_int_float);

    /* NULL checks */
    RUN_TEST(equal_null_null);
    RUN_TEST(not_equal_value_null);

    /* Comparison */
    RUN_TEST(compare_same_values);
    RUN_TEST(compare_different_ints);
    RUN_TEST(compare_strings);

    /* Hash */
    RUN_TEST(hash_equal_values_same_hash);
    RUN_TEST(sequence_equality_after_hashing);
    RUN_TEST(index_fingerprint_collision);
    RUN_TEST(sequence_lookup_after_hashing);
    RUN_TEST(hash_different_values_different_hash);
    RUN_TEST(hash_nan_deterministic);
    RUN_TEST(hash_null);

    /* Set order-independence */
    RUN_TEST(equal_set_same_order);
    RUN_TEST(equal_set_different_order);
    RUN_TEST(not_equal_set_different_elements);
    RUN_TEST(hash_set_order_independent);

    /* List equality */
    RUN_TEST(equal_list_same_order);
    RUN_TEST(not_equal_list_different_order);
    RUN_TEST(not_equal_list_different_length);
    RUN_TEST(equal_empty_lists);

    /* Vector equality */
    RUN_TEST(equal_vector_same_order);
    RUN_TEST(not_equal_vector_different_order);
    RUN_TEST(equal_empty_vectors);

    /* List vs Vector */
    RUN_TEST(equal_list_vs_vector);
    RUN_TEST(equal_empty_list_vs_vector);
    RUN_TEST(not_equal_list_vs_vector);

    /* Map equality */
    RUN_TEST(equal_map_same_order);
    RUN_TEST(equal_map_different_order);
    RUN_TEST(not_equal_map_different_keys);
    RUN_TEST(not_equal_map_different_values);
    RUN_TEST(equal_empty_maps);
    RUN_TEST(hash_map_order_independent);

    /* Nested collections */
    RUN_TEST(equal_nested_collections);
    RUN_TEST(not_equal_nested_different_element);

    /* Tagged values */
    RUN_TEST(equal_tagged_same_tag_and_value);
    RUN_TEST(not_equal_tagged_different_value);
    RUN_TEST(not_equal_tagged_different_tag);
    RUN_TEST(equal_tagged_nested_value);

    /* BigInt */
    RUN_TEST(exact_number_equality);
    RUN_TEST(exact_number_keys);
#if defined(EDN_ENABLE_CLOJURE_EXTENSION) && defined(EDN_ENABLE_EXPERIMENTAL_EXTENSION)
    RUN_TEST(bigratio_grouped_keys);
#endif
    RUN_TEST(equal_bigint);
    RUN_TEST(not_equal_bigint);
    RUN_TEST(not_equal_bigint_vs_int);

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    /* Ratio */
    RUN_TEST(equal_ratio);
    RUN_TEST(not_equal_ratio_different_numerator);
    RUN_TEST(not_equal_ratio_different_denominator);
    RUN_TEST(not_equal_ratio_vs_int);
    RUN_TEST(not_equal_ratio_vs_float);
    RUN_TEST(equal_ratio_negative);
    RUN_TEST(hash_ratio_same_value);
    RUN_TEST(hash_ratio_different_value);

    /* BigRatio */
    RUN_TEST(bigratio_equal_same);
    RUN_TEST(bigratio_unequal_numerator);
    RUN_TEST(bigratio_unequal_denominator);
    RUN_TEST(bigratio_unequal_sign);
    RUN_TEST(bigratio_unequal_to_ratio);
    RUN_TEST(bigratio_hash_equal_for_equal_values);
    RUN_TEST(bigratio_in_set_membership);
    RUN_TEST(bigratio_compare_reflexive);
    RUN_TEST(bigratio_compare_consistent);
    RUN_TEST(ratio_compare_reflexive);
#endif

    TEST_SUMMARY("equality");
}
