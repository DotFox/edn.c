#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "../include/edn.h"
#include "test_framework.h"

/* Test underscore in numeric literals (EDN_ENABLE_EXPERIMENTAL_EXTENSION) */

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION

#include <math.h>

#include "../src/edn_internal.h"

/* Test basic integer parsing with underscores */
TEST(underscore_integer_simple) {
    edn_result_t r = edn_read("1_000", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 1000);

    edn_free(r.value);
}

TEST(underscore_integer_multiple) {
    edn_result_t r = edn_read("1_000_000", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 1000000);

    edn_free(r.value);
}

TEST(underscore_integer_many) {
    edn_result_t r = edn_read("4____2", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 42);

    edn_free(r.value);
}

TEST(underscore_integer_negative) {
    edn_result_t r = edn_read("-1_234", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == -1234);

    edn_free(r.value);
}

TEST(underscore_integer_large) {
    edn_result_t r = edn_read("9_876_543_210", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 9876543210LL);

    edn_free(r.value);
}

/* Test floating point with underscores */
TEST(underscore_float_integer_part) {
    edn_result_t r = edn_read("1_000.5", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 1000.5) < 0.0001);

    edn_free(r.value);
}

TEST(underscore_float_fractional_part) {
    edn_result_t r = edn_read("3.14_15_92", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 3.141592) < 0.000001);

    edn_free(r.value);
}

TEST(underscore_float_both_parts) {
    edn_result_t r = edn_read("1_234.56_78", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 1234.5678) < 0.0001);

    edn_free(r.value);
}

/* Test scientific notation with underscores */
TEST(underscore_scientific_mantissa) {
    edn_result_t r = edn_read("1_500e10", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 1500e10) < 1e12);

    edn_free(r.value);
}

TEST(underscore_scientific_exponent) {
    edn_result_t r = edn_read("1.5e1_0", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 1.5e10) < 1e6);

    edn_free(r.value);
}

TEST(underscore_scientific_both) {
    edn_result_t r = edn_read("1_5.2_5e1_0", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 15.25e10) < 1e8);

    edn_free(r.value);
}

TEST(underscore_scientific_negative_exp) {
    edn_result_t r = edn_read("3e-1_2", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_FLOAT);

    double val;
    edn_double_get(r.value, &val);
    assert(fabs(val - 3e-12) < 1e-15);

    edn_free(r.value);
}

/* Test BigInt with underscores */
TEST(underscore_bigint) {
    edn_result_t r = edn_read("1_234_567_890_123_456_789N", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_BIGINT);

    size_t length;
    bool negative;
    uint8_t radix;
    const char* digits = edn_bigint_get(r.value, &length, &negative, &radix);

    assert(digits != NULL);
    assert(negative == false);
    assert(radix == 10);

    edn_free(r.value);
}

TEST(underscore_bigint_negative) {
    edn_result_t r = edn_read("-9_999_999_999_999_999_999N", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_BIGINT);

    size_t length;
    bool negative;
    uint8_t radix;
    const char* digits = edn_bigint_get(r.value, &length, &negative, &radix);

    assert(digits != NULL);
    assert(negative == true);
    assert(radix == 10);

    edn_free(r.value);
}

/* Test BigDecimal with underscores */
TEST(underscore_bigdec) {
    edn_result_t r = edn_read("1_234.56_78M", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_BIGDEC);

    size_t length;
    bool negative;
    const char* decimal = edn_bigdec_get(r.value, &length, &negative);

    assert(decimal != NULL);
    assert(negative == false);

    edn_free(r.value);
}

TEST(underscore_bigdec_exponent) {
    edn_result_t r = edn_read("1_5.2_5e1_0M", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_BIGDEC);

    edn_free(r.value);
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION

/* Test hex with underscores */
TEST(underscore_hex) {
    edn_result_t r = edn_read("0xDE_AD_BE_EF", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 0xDEADBEEF);

    edn_free(r.value);
}

TEST(underscore_hex_uppercase) {
    edn_result_t r = edn_read("0xFF_FF", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 0xFFFF);

    edn_free(r.value);
}

/* Test octal with underscores */
TEST(underscore_octal) {
    edn_result_t r = edn_read("07_77", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 0777);

    edn_free(r.value);
}

/* Test binary with underscores */
TEST(underscore_binary) {
    edn_result_t r = edn_read("2r1010_1010", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 170); // 0b10101010 = 170

    edn_free(r.value);
}

/* Test radix notation with underscores */
TEST(underscore_radix_36) {
    edn_result_t r = edn_read("36rZ_Z", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_INT);

    int64_t val;
    edn_int64_get(r.value, &val);
    assert(val == 1295); /* 35*36 + 35 */

    edn_free(r.value);
}

TEST(underscore_ratio_denominator) {
    const char* pairs[][2] = {
        {"3/1_000", "3/1000"},
        {"3/1__000", "3/1000"},
        {"-1_500/2_000", "-3/4"},
        {"2_000/1_000", "2"},
        {"0/1_000", "0"},
        {"-0/9_223_372_036_854_775_808", "0"},
        {"1/9_223_372_036_854_775_807", "1/9223372036854775807"},
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        edn_result_t grouped = edn_read_document(pairs[i][0], 0);
        edn_result_t expected = edn_read_document(pairs[i][1], 0);
        assert_int_eq(grouped.error, EDN_OK);
        assert_int_eq(expected.error, EDN_OK);
        assert(edn_value_equal(grouped.value, expected.value));
        edn_free(grouped.value);
        edn_free(expected.value);
    }
}

TEST(underscore_invalid_ratio_denominator) {
    const char* inputs[] = {
        "3/_1000", "3/1000_", "3/0_01", "3/0_0", "3/1_0N", "3/1_0/2",
        "0/_1000", "0/1000_", "0/0_01", "0/0_0", "0/1_0M", "0/1_0.5",
    };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        edn_result_t r = edn_read_document(inputs[i], 0);
        assert_int_eq(r.error, EDN_ERROR_INVALID_NUMBER);
    }
}

#endif /* EDN_ENABLE_CLOJURE_EXTENSION */

/* Test invalid underscore positions */
TEST(underscore_invalid_at_start) {
    edn_result_t r = edn_read("_123", 0);

    /* Should not parse as a number - underscores at start are invalid */
    /* This should parse as a symbol instead */
    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_SYMBOL);

    edn_free(r.value);
}

TEST(underscore_invalid_at_end) {
    const char* inputs[] = {
        "123_",  "1.2_",   "0.1_2__", "1e2_",  "-0E-1_0__", "1.2_e3", "1e2__M",
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        "0xFF_", "0xFF_N", "0xA__M",  "07_7_", "07_7_N",    "07__M",  "2r10_",  "16rFF__",
#endif
    };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        edn_result_t r = edn_read_document(inputs[i], 0);
        assert_int_eq(r.error, EDN_ERROR_INVALID_NUMBER);
        assert_uint_eq(r.error_start.offset, 0);
        assert_uint_eq(r.error_end.offset, strrchr(inputs[i], '_') - inputs[i] + 1);
    }
}

TEST(underscore_consecutive_between_digits) {
    const char* pairs[][2] = {
        {"1.2__5", "1.25"},      {"1e+1__0", "1e10"}, {"0.0__5e-1__2M", "0.05e-12M"},
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        {"0xF__FN", "0xFFN"},    {"07__7N", "077N"},  {"2r1__0", "2r10"},
        {"36rA__M_N", "36rAMN"},
#endif
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        edn_result_t grouped = edn_read_document(pairs[i][0], 0);
        edn_result_t plain = edn_read_document(pairs[i][1], 0);
        assert_int_eq(grouped.error, EDN_OK);
        assert_int_eq(plain.error, EDN_OK);
        assert(edn_value_equal(grouped.value, plain.value));
        edn_free(grouped.value);
        edn_free(plain.value);
    }
}

TEST(underscore_invalid_before_dot) {
    edn_result_t r = edn_read("123_.5", 0);

    /* Should fail - underscore adjacent to decimal point */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

TEST(underscore_invalid_after_dot) {
    edn_result_t r = edn_read("123._5", 0);

    /* Should fail - underscore adjacent to decimal point */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

TEST(underscore_invalid_before_exponent) {
    edn_result_t r = edn_read("123_e10", 0);

    /* Should fail - underscore before exponent marker */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

TEST(underscore_invalid_after_exponent) {
    edn_result_t r = edn_read("123e_10", 0);

    /* Should fail - underscore after exponent marker */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

TEST(underscore_invalid_before_N_suffix) {
    edn_result_t r = edn_read("123_N", 0);

    /* Should fail - underscore before N suffix */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

TEST(underscore_invalid_before_M_suffix) {
    edn_result_t r = edn_read("123.45_M", 0);

    /* Should fail - underscore before M suffix */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

/* Test underscores in collections */
TEST(underscore_in_vector) {
    edn_result_t r = edn_read("[1_000 2_000 3_000]", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_VECTOR);
    assert(edn_vector_count(r.value) == 3);

    edn_value_t* elem0 = edn_vector_get(r.value, 0);
    int64_t val0;
    edn_int64_get(elem0, &val0);
    assert(val0 == 1000);

    edn_value_t* elem1 = edn_vector_get(r.value, 1);
    int64_t val1;
    edn_int64_get(elem1, &val1);
    assert(val1 == 2000);

    edn_value_t* elem2 = edn_vector_get(r.value, 2);
    int64_t val2;
    edn_int64_get(elem2, &val2);
    assert(val2 == 3000);

    edn_free(r.value);
}

TEST(underscore_in_map) {
    edn_result_t r = edn_read("{:count 1_000 :total 5_000}", 0);

    assert(r.error == EDN_OK);
    assert(edn_type(r.value) == EDN_TYPE_MAP);
    assert(edn_map_count(r.value) == 2);

    edn_value_t* val0 = edn_map_get_value(r.value, 0);
    int64_t num0;
    edn_int64_get(val0, &num0);
    assert(num0 == 1000);

    edn_value_t* val1 = edn_map_get_value(r.value, 1);
    int64_t num1;
    edn_int64_get(val1, &num1);
    assert(num1 == 5000);

    edn_free(r.value);
}

/* BigInts that differ only by underscore placement must compare equal. */
TEST(underscore_bigint_equality) {
    edn_result_t a = edn_read("1_000_000N", 0);
    edn_result_t b = edn_read("1000000N", 0);
    edn_result_t c = edn_read("10_00_000N", 0);

    assert(a.error == EDN_OK && b.error == EDN_OK && c.error == EDN_OK);
    assert(edn_value_equal(a.value, b.value));
    assert(edn_value_equal(a.value, c.value));
    assert(edn_value_equal(b.value, c.value));

    assert(edn_value_hash(a.value) == edn_value_hash(b.value));
    assert(edn_value_hash(a.value) == edn_value_hash(c.value));

    const edn_value_t* arr_ab[2] = {a.value, b.value};
    const edn_value_t* arr_ac[2] = {a.value, c.value};
    assert(edn_value_compare(&arr_ab[0], &arr_ab[1]) == 0);
    assert(edn_value_compare(&arr_ac[0], &arr_ac[1]) == 0);

    edn_free(a.value);
    edn_free(b.value);
    edn_free(c.value);
}

/* BigDecimals that differ only by underscore placement must compare equal. */
TEST(underscore_bigdec_equality) {
    edn_result_t a = edn_read("1_000.5M", 0);
    edn_result_t b = edn_read("1000.5M", 0);
    edn_result_t c = edn_read("10_00.5M", 0);

    assert(a.error == EDN_OK && b.error == EDN_OK && c.error == EDN_OK);
    assert(edn_value_equal(a.value, b.value));
    assert(edn_value_equal(a.value, c.value));
    assert(edn_value_equal(b.value, c.value));

    assert(edn_value_hash(a.value) == edn_value_hash(b.value));
    assert(edn_value_hash(a.value) == edn_value_hash(c.value));

    const edn_value_t* arr_ab[2] = {a.value, b.value};
    const edn_value_t* arr_ac[2] = {a.value, c.value};
    assert(edn_value_compare(&arr_ab[0], &arr_ab[1]) == 0);
    assert(edn_value_compare(&arr_ac[0], &arr_ac[1]) == 0);

    edn_free(a.value);
    edn_free(b.value);
    edn_free(c.value);
}

/* Set duplicate detection (linear path, <=16 elements) must catch underscore variants. */
TEST(underscore_set_duplicate_linear) {
    /* BigInts */
    edn_result_t r = edn_read("#{1_000_000N 1000000N}", 0);
    assert(r.error == EDN_ERROR_DUPLICATE_ELEMENT);

    /* BigDecimals */
    edn_result_t r2 = edn_read("#{1_000.5M 1000.5M}", 0);
    assert(r2.error == EDN_ERROR_DUPLICATE_ELEMENT);
}

/* Set duplicate detection (sorted path, >16 elements) exercises edn_value_compare. */
TEST(underscore_set_duplicate_sorted) {
    /* 17 unique padding BigInts + duplicate pair (underscore variants) */
    const char* input = "#{1N 2N 3N 4N 5N 6N 7N 8N 9N 10N 11N 12N 13N 14N 15N 16N 17N "
                        "1_000_000N 1000000N}";
    edn_result_t r = edn_read(input, 0);
    assert(r.error == EDN_ERROR_DUPLICATE_ELEMENT);

    const char* input2 = "#{1M 2M 3M 4M 5M 6M 7M 8M 9M 10M 11M 12M 13M 14M 15M 16M 17M "
                         "1_000.5M 1000.5M}";
    edn_result_t r2 = edn_read(input2, 0);
    assert(r2.error == EDN_ERROR_DUPLICATE_ELEMENT);
}

/* Map duplicate-key detection must catch underscore variants. */
TEST(underscore_map_duplicate_key) {
    edn_result_t r = edn_read("{1_000_000N :a 1000000N :b}", 0);
    assert(r.error == EDN_ERROR_DUPLICATE_KEY);

    edn_result_t r2 = edn_read("{1_000.5M :a 1000.5M :b}", 0);
    assert(r2.error == EDN_ERROR_DUPLICATE_KEY);
}

#else /* EDN_ENABLE_EXPERIMENTAL_EXTENSION not defined */

/* Test that underscores fail when feature is disabled */
TEST(underscore_disabled) {
    edn_result_t r = edn_read("1_000", 0);

    /* Should fail or parse differently when feature is disabled */
    /* The number scanner should stop at the underscore */
    assert(r.error == EDN_ERROR_INVALID_NUMBER);

    edn_free(r.value);
}

#endif /* EDN_ENABLE_EXPERIMENTAL_EXTENSION */

int main(void) {
    printf("Running underscore in numeric tests...\n");

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* Integer tests */
    run_test_underscore_integer_simple();
    run_test_underscore_integer_multiple();
    run_test_underscore_integer_many();
    run_test_underscore_consecutive_between_digits();
    run_test_underscore_integer_negative();
    run_test_underscore_integer_large();

    /* Float tests */
    run_test_underscore_float_integer_part();
    run_test_underscore_float_fractional_part();
    run_test_underscore_float_both_parts();

    /* Scientific notation tests */
    run_test_underscore_scientific_mantissa();
    run_test_underscore_scientific_exponent();
    run_test_underscore_scientific_both();
    run_test_underscore_scientific_negative_exp();

    /* BigInt tests */
    run_test_underscore_bigint();
    run_test_underscore_bigint_negative();

    /* BigDecimal tests */
    run_test_underscore_bigdec();
    run_test_underscore_bigdec_exponent();

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    /* Extended integer format tests */
    run_test_underscore_hex();
    run_test_underscore_hex_uppercase();
    run_test_underscore_octal();
    run_test_underscore_binary();
    run_test_underscore_radix_36();
    run_test_underscore_ratio_denominator();
    run_test_underscore_invalid_ratio_denominator();
#endif

    /* Invalid position tests */
    run_test_underscore_invalid_at_start();
    run_test_underscore_invalid_at_end();
    run_test_underscore_invalid_before_dot();
    run_test_underscore_invalid_after_dot();
    run_test_underscore_invalid_before_exponent();
    run_test_underscore_invalid_after_exponent();
    run_test_underscore_invalid_before_N_suffix();
    run_test_underscore_invalid_before_M_suffix();

    /* Collection tests */
    run_test_underscore_in_vector();
    run_test_underscore_in_map();

    /* Equality / compare / uniqueness sanitization tests */
    run_test_underscore_bigint_equality();
    run_test_underscore_bigdec_equality();
    run_test_underscore_set_duplicate_linear();
    run_test_underscore_set_duplicate_sorted();
    run_test_underscore_map_duplicate_key();

#else
    /* Feature disabled test */
    run_test_underscore_disabled();
#endif

    TEST_SUMMARY("underscore in numeric");
}
