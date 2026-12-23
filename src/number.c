/**
 * EDN.C - Number parsing
 *
 * Single entry point: edn_read_number()
 *
 * Performance optimizations:
 * - SWAR (SIMD Within A Register): 8-digit parallel parsing (5x faster for long integers)
 * - Clinger's fast path: Fast double parsing for 90% of floats (5-10x faster)
 * - Fast path for 1-3 digit integers (2-3x faster, no overflow checks)
 *
 * Zero-copy: stores pointers into input buffer (underscores preserved for BigInt/BigDecimal).
 * Supports: int64, BigInt, doubles, BigDecimal, hex, octal, radix, ratios.
 */

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "edn_internal.h"

/**
 * Digit value lookup table for radix 2-36.
 * Maps ASCII characters to numeric values: '0'-'9' → 0-9, 'A'-'Z'/'a'-'z' → 10-35.
 * Invalid characters map to -1.
 */
static const int8_t DIGIT_VALUES[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0x00-0x0F */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0x10-0x1F */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0x20-0x2F */
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  -1, -1, -1, -1, -1, -1, /* 0x30-0x3F: '0'-'9' */
    -1, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, /* 0x40-0x4F: 'A'-'O' */
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, -1, -1, -1, -1, -1, /* 0x50-0x5F: 'P'-'Z' */
    -1, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, /* 0x60-0x6F: 'a'-'o' */
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, -1, -1, -1, -1, -1, /* 0x70-0x7F: 'p'-'z' */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0x80-0x8F */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0x90-0x9F */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0xA0-0xAF */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0xB0-0xBF */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0xC0-0xCF */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0xD0-0xDF */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, /* 0xE0-0xEF */
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1  /* 0xF0-0xFF */
};

static inline unsigned digit_value(char c) {
    return (unsigned) DIGIT_VALUES[(unsigned char) c];
}

/**
 * SWAR (SIMD Within A Register) - 8-digit parallel parsing.
 * 
 * Parses 8 ASCII digits "12345678" → 12345678 in ~5 CPU cycles vs ~16-24 for scalar.
 * Uses bit manipulation to extract and combine digit values in parallel.
 * 
 * Technique from simdjson (github.com/simdjson/simdjson) and Johnny Lee's blog
 * (johnnylee-sde.github.io/Fast-numeric-string-to-int/).
 * 
 * Magic constants combine digits via multiplication and shifts:
 * - 2561: Combines adjacent bytes (ab → a*10 + b)
 * - 6553601: Combines 2-byte pairs (abcd → ab*100 + cd)
 * - 42949672960001: Final 8-digit combination
 */

/**
 * Check if next 8 bytes are all ASCII digits '0'-'9'.
 * Uses SWAR to check all 8 bytes in parallel (faster than 8 individual checks).
 */
static inline bool is_made_of_eight_digits_fast(const char* chars) {
    uint64_t val;
    memcpy(&val, chars, 8);

    return ((val & 0xF0F0F0F0F0F0F0F0) == 0x3030303030303030) &&
           (((val + 0x0606060606060606) & 0xF0F0F0F0F0F0F0F0) == 0x3030303030303030);
}

/**
 * Parse 8 consecutive decimal digits using SWAR.
 * 
 * Requires: chars[0..7] must all be ASCII digits '0'-'9'.
 * Returns: Numeric value 0-99999999.
 * 
 * Algorithm:
 * 1. Extract digit values from ASCII (mask with 0x0F)
 * 2. Combine pairs: 12 34 56 78 → 12, 34, 56, 78
 * 3. Final combination: 1234, 5678 → 12345678
 */
static inline uint32_t parse_eight_digits_unrolled(const char* chars) {
    uint64_t val;
    memcpy(&val, chars, 8);

    val = (val & 0x0F0F0F0F0F0F0F0F) * 2561 >> 8;
    val = (val & 0x00FF00FF00FF00FF) * 6553601 >> 16;
    return (uint32_t) ((val & 0x0000FFFF0000FFFF) * 42949672960001 >> 32);
}

/**
 * Peek next character without advancing parser.
 */
static inline char peek_char(edn_parser_t* parser) {
    if (parser->current >= parser->end) {
        return '\0';
    }
    return *parser->current;
}

/**
 * Advance parser by one character.
 */
static inline void advance_char(edn_parser_t* parser) {
    if (parser->current < parser->end) {
        parser->current++;
    }
}

/**
 * Set parser error.
 */
static inline void set_number_error(edn_parser_t* parser, const char* start, const char* message) {
    edn_parser_set_error(parser, EDN_ERROR_INVALID_NUMBER, message, start, parser->current);
}

/* Only decimal tokens pass NULL because they can still become floats or
 * ratios. For prefixed integers, UINT64_MAX marks an overflow across digit
 * groups. The remaining digits and separators still need validation. */
static inline const char* scan_digit_run(const char* p, const char* end, uint8_t radix,
                                         uint64_t* magnitude) {
    if (!magnitude) {
        while (p < end && (unsigned) (*p - '0') < 10)
            p++;
        return p;
    }

    if (*magnitude != UINT64_MAX) {
        uint64_t value = *magnitude;
        const uint64_t limit = (uint64_t) INT64_MAX + 1;
        /* Below this bound even appending 35 in base 36 fits. */
        const uint64_t safe = (limit - 35) / 36;
        while (p < end) {
            unsigned digit = digit_value(*p);
            if (digit >= radix)
                break;
            if (value > safe && value > (limit - digit) / radix) {
                *magnitude = UINT64_MAX;
                goto skip_digits;
            }
            value = value * radix + digit;
            p++;
        }
        *magnitude = value;
        return p;
    }

skip_digits:
    while (p < end && digit_value(*p) < radix)
        p++;
    return p;
}

static inline bool scan_number_digits(edn_parser_t* parser, const char* start, uint8_t radix,
                                      uint64_t* magnitude) {
    const char* p = scan_digit_run(parser->current, parser->end, radix, magnitude);
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    while (p < parser->end && *p == '_') {
        do {
            p++;
        } while (p < parser->end && *p == '_');
        const char* next = scan_digit_run(p, parser->end, radix, magnitude);
        if (next == p) {
            parser->current = p;
            set_number_error(parser, start, "Expected digit after underscore");
            return false;
        }
        p = next;
    }
#else
    (void) start;
#endif
    parser->current = p;
    return true;
}

static inline bool validate_number_delimiter(edn_parser_t* parser, const char* start) {
    if (parser->current >= parser->end || is_delimiter((unsigned char) *parser->current)) {
        return true;
    }
    set_number_error(parser, start, "Number must be followed by whitespace or delimiter");
    return false;
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
static const char* scan_ratio_denominator(edn_parser_t* parser, const char* start) {
    advance_char(parser);
    const char* digits = parser->current;
    char c = peek_char(parser);
    if (c < '0' || c > '9') {
        set_number_error(parser, start, "Expected digit after '/' in ratio");
        return NULL;
    }

    if (c == '0') {
        advance_char(parser);
        c = peek_char(parser);
        if (parser->current == parser->end || is_delimiter((unsigned char) c)) {
            set_number_error(parser, start, "Divide by zero");
        } else if (c >= '0' && c <= '9') {
            set_number_error(parser, start, "Leading zeros not allowed in ratio denominator");
        } else {
            set_number_error(parser, start, "Invalid character in ratio denominator");
        }
        return NULL;
    }

    if (!scan_number_digits(parser, start, 10, NULL))
        return NULL;
    c = peek_char(parser);
    if (c == 'N' || c == 'M' || c == '/') {
        set_number_error(parser, start, "Suffix not allowed on ratio denominator");
        return NULL;
    }
    if (parser->current < parser->end && !is_delimiter((unsigned char) c)) {
        set_number_error(parser, start, "Invalid character after ratio denominator");
        return NULL;
    }
    return digits;
}

/*
 * Binary GCD algorithm (Stein's algorithm)
 */
static uint64_t ratio_gcd(uint64_t a, uint64_t b) {
    /* Operates on magnitudes: negating a signed INT64_MIN would overflow. */

    /* Handle edge cases */
    if (a == 0)
        return b;
    if (b == 0)
        return a;

    /* Find common factor of 2 */
    int shift = 0;
    while (((a | b) & 1) == 0) {
        a >>= 1;
        b >>= 1;
        shift++;
    }

    /* Remove remaining factors of 2 from a */
    while ((a & 1) == 0) {
        a >>= 1;
    }

    /* Main loop */
    do {
        /* Remove factors of 2 from b */
        while ((b & 1) == 0) {
            b >>= 1;
        }

        /* Ensure a <= b, swap if needed */
        if (a > b) {
            uint64_t temp = a;
            a = b;
            b = temp;
        }

        /* Subtract: b = b - a (both are odd) */
        b = b - a;
    } while (b != 0);

    /* Restore common factors of 2 */
    return a << shift;
}
#endif

/**
 * Helper to set BigInt fields.
 */
static inline void set_bigint(edn_value_t* value, const char* digits, size_t length, bool negative,
                              uint8_t radix) {
    value->type = EDN_TYPE_BIGINT;
    value->as.bigint.digits = digits;
    value->as.bigint.length = length;
    value->as.bigint.negative = negative;
    value->as.bigint.radix = radix;
    value->as.bigint.cleaned = NULL; /* Lazy cleaning */
}

/**
 * Helper to set BigDecimal fields.
 */
static inline void set_bigdec(edn_value_t* value, const char* decimal, size_t length,
                              bool negative) {
    value->type = EDN_TYPE_BIGDEC;
    value->as.bigdec.decimal = decimal;
    value->as.bigdec.length = length;
    value->as.bigdec.negative = negative;
    value->as.bigdec.cleaned = NULL; /* Lazy cleaning */
}

static inline int64_t signed_magnitude(uint64_t value, bool negative) {
    if (!negative)
        return (int64_t) value;
    return value == (uint64_t) INT64_MAX + 1 ? INT64_MIN : -(int64_t) value;
}

static bool parse_decimal_int64(const char* ptr, const char* end, int64_t* out, bool negative) {
    uint64_t value = 0;
    if (end - ptr <= 3) {
        while (ptr < end) {
            char c = *ptr++;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
            if (c == '_')
                continue;
#endif
            value = value * 10 + (unsigned) (c - '0');
        }
        *out = negative ? -(int64_t) value : (int64_t) value;
        return true;
    }
    const uint64_t limit = (uint64_t) INT64_MAX + negative;

    while (end - ptr >= 8 && is_made_of_eight_digits_fast(ptr)) {
        const uint64_t multiplier = 100000000;
        if (value > limit / multiplier)
            return false;
        value = value * multiplier + parse_eight_digits_unrolled(ptr);
        if (value > limit)
            return false;
        ptr += 8;
    }

    while (ptr < end) {
        char c = *ptr++;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        if (c == '_')
            continue;
#endif
        unsigned digit = (unsigned) (c - '0');
        if (value > limit / 10 || (value == limit / 10 && digit > limit % 10))
            return false;
        value = value * 10 + digit;
    }
    *out = signed_magnitude(value, negative);
    return true;
}

/**
 * Fast double parsing using Clinger's algorithm (1990).
 * 
 * Two-stage approach:
 * 1. Fast path: Exponents in [-22, 22] and mantissa < 2^53 (90% of cases, 5-10x faster)
 * 2. Slow path: Fall back to strtod() for complex cases
 * 
 * Fast path guarantees exact IEEE 754 representation via precomputed powers of 10.
 * Reference: "How to Read Floating Point Numbers Accurately" - William Clinger
 */

/**
 * Precomputed powers of 10 for Clinger fast path.
 * Exactly representable in IEEE 754 double precision.
 */
static const double POWER_OF_TEN_POSITIVE[23] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                                                 1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                                 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

/**
 * Clinger's algorithm fast path.
 * 
 * Constraints: exponent in [-22, 22], mantissa < 2^53.
 * Returns true if successful, false to fall back to strtod().
 */
static inline bool parse_double_fast(int64_t mantissa, int64_t exponent, bool negative,
                                     double* out) {
    if (exponent < -22 || exponent > 22) {
        return false;
    }

    if (mantissa > 9007199254740991LL) { /* 2^53 - 1 */
        return false;
    }

    double d = (double) mantissa;

#if FLT_EVAL_METHOD == 0 && !defined(__FAST_MATH__)
    if (exponent < 0) {
        d = d / POWER_OF_TEN_POSITIVE[-exponent];
    } else {
        d = d * POWER_OF_TEN_POSITIVE[exponent];
    }
#else
    return false;
#endif

    *out = negative ? -d : d;
    return true;
}

/**
 * Parse double from buffer.
 * 
 * Format: [sign] integer [. fraction] [e/E [sign] exponent]
 * 
 * Strategy:
 * 1. Parse mantissa (integer + fractional parts combined)
 * 2. Compute effective exponent
 * 3. Try Clinger fast path (90% success rate)
 * 4. Fall back to strtod() for edge cases
 * 
 * Skips underscores if EDN_ENABLE_EXPERIMENTAL_EXTENSION is enabled.
 *
 * Returns false only if the strtod() fallback cannot allocate memory.
 */
bool edn_parse_double(const char* start, const char* end, double* out) {
    const char* ptr = start;
    bool negative = false;

    /* Parse sign */
    if (ptr < end && (*ptr == '-' || *ptr == '+')) {
        negative = (*ptr == '-');
        ptr++;
    }

    /* Parse integer and fractional parts into mantissa. Accumulate as uint64_t
     * (well-defined wraparound) — any overflow trips digit_count > 15 below
     * and forces the strtod fallback, so the bogus mantissa is never used. */
    uint64_t mantissa_u = 0;
    size_t digit_count = 0;

    /* Integer part */
    while (ptr < end && ((*ptr >= '0' && *ptr <= '9')
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
                         || *ptr == '_'
#endif
                         )) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        if (*ptr == '_') {
            ptr++;
            continue;
        }
#endif
        mantissa_u = mantissa_u * 10u + (uint64_t) (*ptr - '0');
        digit_count++;
        ptr++;
    }

    /* Fractional part */
    int64_t exponent = 0;
    if (ptr < end && *ptr == '.') {
        ptr++;
        size_t frac_digits = 0;
        while (ptr < end && ((*ptr >= '0' && *ptr <= '9')
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
                             || *ptr == '_'
#endif
                             )) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
            if (*ptr == '_') {
                ptr++;
                continue;
            }
#endif
            mantissa_u = mantissa_u * 10u + (uint64_t) (*ptr - '0');
            frac_digits++;
            ptr++;
        }
        exponent = -(int64_t) frac_digits;
        digit_count += frac_digits;
    }

    const char* mantissa_end = ptr;
    if (ptr < end && (*ptr == 'e' || *ptr == 'E')) {
        ptr++;
        bool exp_negative = false;
        if (ptr < end && (*ptr == '-' || *ptr == '+')) {
            exp_negative = (*ptr == '-');
            ptr++;
        }

        int64_t magnitude = 0;
        while (ptr < end && ((*ptr >= '0' && *ptr <= '9')
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
                             || *ptr == '_'
#endif
                             )) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
            if (*ptr == '_') {
                ptr++;
                continue;
            }
#endif
            int digit = *ptr++ - '0';
            if (magnitude > (INT64_MAX - digit) / 10) {
                magnitude = INT64_MAX;
                break;
            }
            magnitude = magnitude * 10 + digit;
        }
        if (exp_negative)
            exponent = exponent < INT64_MIN + magnitude ? INT64_MIN : exponent - magnitude;
        else
            exponent += magnitude;
    }

    /* Try Clinger fast path (90% of cases). Pass mantissa as int64_t — safe
     * because digit_count <= 15 guarantees the value fits. */
    double result;
    if (digit_count <= 15 && parse_double_fast((int64_t) mantissa_u, exponent, negative, &result)) {
        *out = result;
        return true;
    }

    /* An integer significand avoids the locale-specific radix character in
     * strtod. Keep every digit for rounding, e.g. 1.5e30 becomes 15e29. */
    char stack_buffer[512];
    const size_t suffix = sizeof("e-9223372036854775808");
    size_t size = (size_t) (mantissa_end - start) + suffix;
    char* buffer = size <= sizeof(stack_buffer) ? stack_buffer : malloc(size);
    if (!buffer)
        return false;

    char* dst = buffer;
    for (const char* p = start; p < mantissa_end; p++) {
        if (*p != '.' && *p != '_')
            *dst++ = *p;
    }
    snprintf(dst, suffix, "e%lld", (long long) exponent);

    /* On overflow strtod() returns infinity, on underflow zero or a subnormal:
     * both are the values wanted here, so ERANGE is not an error. */
    result = strtod(buffer, NULL);

    if (buffer != stack_buffer) {
        free(buffer);
    }

    *out = result;
    return true;
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
typedef enum { INTEGER_HEX, INTEGER_OCTAL, INTEGER_RADIX } integer_notation_t;

static edn_value_t* read_prefixed_integer(edn_parser_t* parser, const char* start, bool negative,
                                          uint8_t radix, integer_notation_t notation) {
    const char* digits = parser->current;
    if (digit_value(peek_char(parser)) >= radix) {
        const char* message = notation == INTEGER_RADIX ? "Expected digit after radix specifier"
                                                        : "Expected hex digit after 0x";
        set_number_error(parser, start, message);
        return NULL;
    }
    uint64_t magnitude = 0;
    if (!scan_number_digits(parser, start, radix, &magnitude))
        return NULL;
    const char* end = parser->current;
    char c = peek_char(parser);

    /* In bases 23 and above the digit scanner has already consumed M. */
    if (c == 'M') {
        advance_char(parser);
        set_number_error(parser, start, "BigDecimal suffix requires decimal notation");
        return NULL;
    }
    bool bigint = notation != INTEGER_RADIX && c == 'N';
    if (bigint)
        advance_char(parser);
    if (peek_char(parser) == '/') {
        const char* message = "Ratio notation not allowed with radix integers";
        if (notation == INTEGER_HEX)
            message = "Ratio notation not allowed with hexadecimal integers";
        else if (notation == INTEGER_OCTAL)
            message = "Ratio notation not allowed with octal integers";
        set_number_error(parser, start, message);
        return NULL;
    }
    if (!validate_number_delimiter(parser, start))
        return NULL;

    edn_value_t* value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        set_number_error(parser, start, "Out of memory");
        return NULL;
    }
    value->arena = parser->arena;
    if (bigint || magnitude > (uint64_t) INT64_MAX + negative) {
        set_bigint(value, digits, end - digits, negative, radix);
    } else {
        value->type = EDN_TYPE_INT;
        value->as.integer = signed_magnitude(magnitude, negative);
    }
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    return value;
}
#endif

/**
 * Main entry point for number parsing.
 *
 * Precondition: parser->current points to sign or first digit of number.
 * Uses zero-copy approach: stores pointers into input buffer.
 */
edn_value_t* edn_read_number(edn_parser_t* parser) {
    const char* start = parser->current;
    const char* digits_start = start;
    bool negative = false;
    bool has_decimal_point = false;
    bool has_exponent = false;

    char c = peek_char(parser);

    /* Parse sign */
    if (c == '-' || c == '+') {
        negative = (c == '-');
        advance_char(parser);
        digits_start = parser->current;
        c = peek_char(parser);
    }

    /* Check for radix notation: NrDDDD (e.g., 16rFF, 2r1010) */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (c >= '0' && c <= '9') {
        /* Look ahead for 'r' to detect radix notation */
        const char* r_pos = parser->current;
        while (r_pos < parser->end && *r_pos >= '0' && *r_pos <= '9') {
            r_pos++;
        }

        if (r_pos < parser->end && (*r_pos == 'r' || *r_pos == 'R') && r_pos > parser->current) {
            /* Parse radix value */
            int radix_val = 0;
            for (const char* p = parser->current; p < r_pos; p++) {
                radix_val = radix_val * 10 + (*p - '0');
            }

            if (radix_val < 2 || radix_val > 36) {
                set_number_error(parser, start, "Radix must be between 2 and 36");
                return NULL;
            }
            parser->current = r_pos + 1;
            return read_prefixed_integer(parser, start, negative, (uint8_t) radix_val,
                                         INTEGER_RADIX);
        }
    }
#endif

    /* Check for zero prefix */
    if (c == '0') {
        advance_char(parser);
        c = peek_char(parser);

#ifdef EDN_ENABLE_CLOJURE_EXTENSION

        /* Skip all following zeros */
        while (c == '0') {
            advance_char(parser);
            c = peek_char(parser);
        }

        if (c == 'x' || c == 'X') {
            advance_char(parser);
            return read_prefixed_integer(parser, start, negative, 16, INTEGER_HEX);
        }

        if (c >= '1' && c <= '7')
            return read_prefixed_integer(parser, start, negative, 8, INTEGER_OCTAL);

        if (c == '8' || c == '9') {
            /* Invalid: 08 or 09 */
            set_number_error(parser, start, "Invalid octal digit");
            return NULL;
        }
#else
        /* Standard EDN: reject leading zeros before digits */
        if (c >= '0' && c <= '9') {
            set_number_error(parser, start, "Leading zeros not allowed");
            return NULL;
        }
#endif

        /* Check what follows zero */
        if (c == '.') {
            /* Float: 0.5 */
            has_decimal_point = true;
            goto parse_decimal_part;
        }


        if (c == 'N') {
            /* BigInt: 0N */
            advance_char(parser);
            goto create_bigint_zero;
        }

        if (c == 'M') {
            /* BigDecimal: 0M */
            advance_char(parser);
            goto create_bigdec_zero;
        }

        if (c == 'e' || c == 'E') {
            /* Scientific: 0e10 */
            has_exponent = true;
            goto parse_exponent;
        }

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        /* A valid denominator of any size leaves the result zero. */
        if (c == '/' && !scan_ratio_denominator(parser, start))
            return NULL;
#endif

        goto create_integer_zero;
    }

    if (!scan_number_digits(parser, start, 10, NULL))
        return NULL;
    c = peek_char(parser);

    /* Check for decimal point */
    if (c == '.') {
        has_decimal_point = true;
    parse_decimal_part:
        advance_char(parser);
        c = peek_char(parser);

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        /* Underscore immediately after decimal point is invalid */
        if (c == '_') {
            set_number_error(parser, start, "Underscore cannot be adjacent to decimal point");
            return NULL;
        }
#endif

#ifndef EDN_ENABLE_CLOJURE_EXTENSION
        if (c < '0' || c > '9') {
            set_number_error(parser, start, "Expected digit after decimal point");
            return NULL;
        }
#endif

        if (!scan_number_digits(parser, start, 10, NULL))
            return NULL;
        c = peek_char(parser);
    }

    /* Check for exponent */
    if (c == 'e' || c == 'E') {
        has_exponent = true;
    parse_exponent:
        advance_char(parser);
        c = peek_char(parser);

        /* Optional sign */
        if (c == '+' || c == '-') {
            advance_char(parser);
            c = peek_char(parser);
        }

        /* Exponent digits */
        if (c < '0' || c > '9') {
            set_number_error(parser, start, "Expected exponent digits");
            return NULL;
        }

        if (!scan_number_digits(parser, start, 10, NULL))
            return NULL;
        c = peek_char(parser);
    }

    /* Check for suffixes */
    const char* digits_end = parser->current;
    bool is_bigint_suffix = false;
    bool is_bigdec_suffix = false;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    const char* denom_start = NULL;
#endif

    if (c == 'N' && !has_decimal_point && !has_exponent) {
        is_bigint_suffix = true;
        advance_char(parser);
    } else if (c == 'M') {
        is_bigdec_suffix = true;
        advance_char(parser);
    }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    else if (c == '/' && !has_decimal_point && !has_exponent) {
        denom_start = scan_ratio_denominator(parser, start);
        if (!denom_start)
            return NULL;
    }
#endif

    /* Create value based on type */
    edn_value_t* value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        set_number_error(parser, start, "Out of memory");
        return NULL;
    }
    value->arena = parser->arena;

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (denom_start) {
        const char* denom_end = parser->current;
        int64_t numerator;
        int64_t denominator;
        bool numer_overflow = !parse_decimal_int64(digits_start, digits_end, &numerator, negative);
        bool denom_overflow = !parse_decimal_int64(denom_start, denom_end, &denominator, false);

        if (numer_overflow || denom_overflow) {
            if (!denom_overflow && denominator == 1) {
                set_bigint(value, digits_start, digits_end - digits_start, negative, 10);
            } else {
                /* Overflow - create BigRatio (store as strings) */
                value->type = EDN_TYPE_BIGRATIO;
                value->as.bigratio.numerator = digits_start;
                value->as.bigratio.numer_length = digits_end - digits_start;
                value->as.bigratio.numer_negative = negative;
                value->as.bigratio.denominator = denom_start;
                value->as.bigratio.denom_length = denom_end - denom_start;
            }
        } else {
            /* The denominator is at least 1 here, so g fits in int64_t. */
            uint64_t numer_magnitude =
                numerator < 0 ? 0 - (uint64_t) numerator : (uint64_t) numerator;
            int64_t g = (int64_t) ratio_gcd(numer_magnitude, (uint64_t) denominator);
            if (g > 1) {
                numerator /= g;
                denominator /= g;
            }

            /* If denominator is 1, return the integer */
            if (denominator == 1) {
                value->type = EDN_TYPE_INT;
                value->as.integer = numerator;
                value->source_start = start - parser->input;
                value->source_end = parser->current - parser->input;
                return value;
            }

            value->type = EDN_TYPE_RATIO;
            value->as.ratio.numerator = numerator;
            value->as.ratio.denominator = denominator;
        }
    } else
#endif
        if (is_bigdec_suffix) {
        /* BigDecimal - store pointer to digits with underscores */
        set_bigdec(value, digits_start, digits_end - digits_start, negative);
    } else if (is_bigint_suffix) {
        /* BigInt - store pointer to digits with underscores */
        set_bigint(value, digits_start, digits_end - digits_start, negative, 10);
    } else if (has_decimal_point || has_exponent) {
        /* Double */
        value->type = EDN_TYPE_FLOAT;
        if (!edn_parse_double(start, digits_end, &value->as.floating)) {
            set_number_error(parser, start, "Out of memory");
            return NULL;
        }
    } else {
        /* Try to fit in int64 */
        int64_t num;
        if (parse_decimal_int64(digits_start, digits_end, &num, negative)) {
            value->type = EDN_TYPE_INT;
            value->as.integer = num;
        } else {
            /* Overflow - becomes BigInt */
            set_bigint(value, digits_start, digits_end - digits_start, negative, 10);
        }
    }

    if (!validate_number_delimiter(parser, start)) {
        return NULL;
    }
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    return value;

    /* Special cases for zero */
create_integer_zero:
    value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        set_number_error(parser, start, "Out of memory");
        return NULL;
    }
    value->arena = parser->arena;
    value->type = EDN_TYPE_INT;
    value->as.integer = 0;
    if (!validate_number_delimiter(parser, start)) {
        return NULL;
    }
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    return value;

create_bigint_zero:
    value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        set_number_error(parser, start, "Out of memory");
        return NULL;
    }
    value->arena = parser->arena;
    set_bigint(value, "0", 1, negative, 10);
    if (!validate_number_delimiter(parser, start)) {
        return NULL;
    }
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    return value;

create_bigdec_zero:
    value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        set_number_error(parser, start, "Out of memory");
        return NULL;
    }
    value->arena = parser->arena;
    set_bigdec(value, "0", 1, negative);
    if (!validate_number_delimiter(parser, start)) {
        return NULL;
    }
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    return value;
}
