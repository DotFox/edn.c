#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../include/edn.h"
#include "test_framework.h"

/* Test fast double parsing with Clinger's algorithm */

TEST(test_fast_double_simple) {
    /* Simple decimal: 3.14 */
    const char* input = "3.14";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - 3.14) < 0.0001);

    edn_free(result.value);
}

TEST(test_fast_double_negative) {
    /* Negative: -2.5 */
    const char* input = "-2.5";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - (-2.5)) < 0.0001);

    edn_free(result.value);
}

TEST(test_fast_double_integer_part_only) {
    /* Integer as double: 42.0 */
    const char* input = "42.0";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - 42.0) < 0.0001);

    edn_free(result.value);
}

TEST(test_fast_double_small_exponent) {
    /* Scientific with small exponent: 1.5e2 = 150 */
    const char* input = "1.5e2";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - 150.0) < 0.0001);

    edn_free(result.value);
}

TEST(test_fast_double_negative_exponent) {
    /* Scientific with negative exponent: 1.5e-2 = 0.015 */
    const char* input = "1.5e-2";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - 0.015) < 0.0001);

    edn_free(result.value);
}

TEST(test_fast_double_boundary_exponent) {
    /* Exponent at boundary: 1.0e22 (still in fast path) */
    const char* input = "1.0e22";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(d == 1.0e22);

    edn_free(result.value);
}

TEST(test_slow_double_large_exponent) {
    /* Large exponent (fallback to strtod): 1.5e100 */
    const char* input = "1.5e100";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(d == 1.5e100);

    edn_free(result.value);
}

TEST(test_fast_double_many_decimals) {
    /* Many decimal places: 0.123456789 */
    const char* input = "0.123456789";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(fabs(d - 0.123456789) < 0.000000001);

    edn_free(result.value);
}

TEST(test_fast_double_zero) {
    /* Zero: 0.0 */
    const char* input = "0.0";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(d == 0.0);

    edn_free(result.value);
}

TEST(test_fast_double_very_small) {
    /* Very small: 1.0e-20 */
    const char* input = "1.0e-20";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_FLOAT);

    double d;
    assert(edn_double_get(result.value, &d));
    assert(d == 1.0e-20);

    edn_free(result.value);
}

TEST(test_double_in_vector) {
    /* Test fast doubles in a vector */
    const char* input = "[3.14 -2.5 1.5e2 0.123]";
    edn_result_t result = edn_read(input, strlen(input));
    assert(result.value != NULL);
    assert(edn_type(result.value) == EDN_TYPE_VECTOR);

    edn_value_t* elem;
    double d;

    elem = edn_vector_get(result.value, 0);
    assert(elem != NULL);
    assert(edn_double_get(elem, &d));
    assert(fabs(d - 3.14) < 0.0001);

    elem = edn_vector_get(result.value, 1);
    assert(elem != NULL);
    assert(edn_double_get(elem, &d));
    assert(fabs(d - (-2.5)) < 0.0001);

    elem = edn_vector_get(result.value, 2);
    assert(elem != NULL);
    assert(edn_double_get(elem, &d));
    assert(fabs(d - 150.0) < 0.0001);

    elem = edn_vector_get(result.value, 3);
    assert(elem != NULL);
    assert(edn_double_get(elem, &d));
    assert(fabs(d - 0.123) < 0.0001);

    edn_free(result.value);
}

TEST(test_double_common_values) {
    /* Test common double values that should hit fast path */
    const char* inputs[] = {"0.5", "1.0", "2.0", "10.0", "100.0", "0.1", "0.01", "0.001"};
    double expected[] = {0.5, 1.0, 2.0, 10.0, 100.0, 0.1, 0.01, 0.001};

    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        edn_result_t result = edn_read(inputs[i], strlen(inputs[i]));
        assert(result.value != NULL);
        assert(edn_type(result.value) == EDN_TYPE_FLOAT);

        double d;
        assert(edn_double_get(result.value, &d));
        assert(fabs(d - expected[i]) < 0.0001);

        edn_free(result.value);
    }
}

/* Correct rounding (issue #27). */
typedef struct {
    const char* input;
    double expected;
} double_case_t;

#define CASE(x) {#x, x}

static bool check_double_cases(const double_case_t* cases, size_t count) {
    bool ok = true;
    for (size_t i = 0; i < count; i++) {
        edn_result_t r = edn_read(cases[i].input, strlen(cases[i].input));
        double d = 0.0;
        if (r.error != EDN_OK || edn_type(r.value) != EDN_TYPE_FLOAT ||
            !edn_double_get(r.value, &d)) {
            printf("\n      %s: not parsed as a float", cases[i].input);
            ok = false;
        } else if (d != cases[i].expected) {
            printf("\n      %s: expected %.17g, got %.17g", cases[i].input, cases[i].expected, d);
            ok = false;
        }
        edn_free(r.value);
    }
    return ok;
}

TEST(test_decimal_conversion_locale) {
    static const char* locales[] = {"de_DE.UTF-8", "fr_FR.UTF-8", "German_Germany.1252"};
    static const double_case_t cases[] = {
        CASE(1.5e30),
        CASE(-1.234567890123456),
        CASE(1.234567890123456e-100),
    };
    for (size_t i = 0; i < sizeof(locales) / sizeof(locales[0]); i++) {
        if (setlocale(LC_NUMERIC, locales[i]))
            break;
    }
    bool ok = check_double_cases(cases, sizeof(cases) / sizeof(cases[0]));
    edn_result_t r = edn_read_document("-1.50M", 0);
    double d;
    bool decimal_ok = edn_number_as_double(r.value, &d) && d == -1.5;
    edn_free(r.value);
    setlocale(LC_NUMERIC, "C");
    assert_true(ok);
    assert_true(decimal_ok);
}

TEST(test_decimal_conversion_extreme_exponents) {
    char input[1100] = "0.";
    memset(input + 2, '0', 1050);
    strcpy(input + 1052, "1e1051");
    const double_case_t cases[] = {
        {input, 1.0},
        {"1.25e99999999999999999999", INFINITY},
        {"1.25e-99999999999999999999", 0.0},
        {"0.0e99999999999999999999", 0.0},
    };
    assert_true(check_double_cases(cases, sizeof(cases) / sizeof(cases[0])));
}

TEST(test_fast_double_issue_27_examples) {
    static const double_case_t cases[] = {
        CASE(1.2), CASE(0.3), CASE(1.2e-3), CASE(0.9500774600315), CASE(-1.2), CASE(-0.3),
    };
    assert_true(check_double_cases(cases, sizeof(cases) / sizeof(cases[0])));
}

TEST(test_fast_double_negative_exponents_correctly_rounded) {
    /* Two inputs per effective exponent -1..-22 (decimal-point and e-notation),
     * each one misrounded by multiplying with the inexact 1e-k. Plus fast-path
     * boundaries: max 15-digit mantissa and exponent -22. */
    static const double_case_t cases[] = {
        CASE(3.4),
        CASE(63e-1),
        CASE(2.28),
        CASE(205386982542441e-2),
        CASE(13.716),
        CASE(2028465e-3),
        CASE(67657481.6582),
        CASE(226e-4),
        CASE(0.00035),
        CASE(752715e-5),
        CASE(0.003017),
        CASE(8454606014e-6),
        CASE(5082.9578815),
        CASE(85999e-7),
        CASE(798023.31552011),
        CASE(44075585992e-8),
        CASE(25014.415949303),
        CASE(675399725582353e-9),
        CASE(0.0007975774),
        CASE(232588151931837e-10),
        CASE(0.00000041339),
        CASE(6416324555417e-11),
        CASE(0.000000000077),
        CASE(22e-12),
        CASE(6.0200472810511),
        CASE(72803790813737e-13),
        CASE(0.00462550667112),
        CASE(346e-14),
        CASE(0.000003580063711),
        CASE(3702430458648e-15),
        CASE(0.0007181619528819),
        CASE(69420626229654e-16),
        CASE(0.00000509863733292),
        CASE(46114387363e-17),
        CASE(0.000606662913588881),
        CASE(774e-18),
        CASE(0.0000000000007637332),
        CASE(1853517e-19),
        CASE(0.00000000000689591512),
        CASE(5358248267484e-20),
        CASE(0.000000000000000000982),
        CASE(892343669e-21),
        CASE(0.0000000000000000000644),
        CASE(817303528632749e-22),
        /* fast-path boundaries */
        CASE(1e-22),
        CASE(999999999999999e-22),
        CASE(999999999999999e-1),
        CASE(0.999999999999999),
    };
    assert_true(check_double_cases(cases, sizeof(cases) / sizeof(cases[0])));
}

TEST(test_fast_double_negative_sign_is_symmetric) {
    /* -x must be exactly the negation of x (sign is applied after rounding) */
    const char* inputs[] = {"1.2", "0.3", "817303528632749e-22", "0.9500774600315"};
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        char neg[64];
        snprintf(neg, sizeof(neg), "-%s", inputs[i]);
        edn_result_t p = edn_read(inputs[i], strlen(inputs[i]));
        edn_result_t n = edn_read(neg, strlen(neg));
        double dp = 0.0, dn = 0.0;
        bool ok = edn_double_get(p.value, &dp) && edn_double_get(n.value, &dn);
        edn_free(p.value);
        edn_free(n.value);
        assert_true(ok);
        assert_double_eq(dn, -dp);
    }
}

int main(void) {
    printf("Running fast double parsing tests...\n\n");

    RUN_TEST(test_fast_double_simple);
    RUN_TEST(test_fast_double_negative);
    RUN_TEST(test_fast_double_integer_part_only);
    RUN_TEST(test_fast_double_small_exponent);
    RUN_TEST(test_fast_double_negative_exponent);
    RUN_TEST(test_fast_double_boundary_exponent);
    RUN_TEST(test_slow_double_large_exponent);
    RUN_TEST(test_fast_double_many_decimals);
    RUN_TEST(test_fast_double_zero);
    RUN_TEST(test_fast_double_very_small);
    RUN_TEST(test_double_in_vector);
    RUN_TEST(test_double_common_values);
    RUN_TEST(test_decimal_conversion_locale);
    RUN_TEST(test_decimal_conversion_extreme_exponents);
    RUN_TEST(test_fast_double_issue_27_examples);
    RUN_TEST(test_fast_double_negative_exponents_correctly_rounded);
    RUN_TEST(test_fast_double_negative_sign_is_symmetric);

    TEST_SUMMARY("fast double parsing");
}
