#include <string.h>

#include "edn_internal.h"
#include "simd_internal.h"

/* SIMD whitespace skipping - platform-specific implementations */

#if defined(__wasm__) && defined(__wasm_simd128__)

static inline const char* edn_simd_find_newline_wasm(const char* ptr, const char* end) {
    /* Process 16 bytes at a time with WASM SIMD128 */
    while (ptr + 16 <= end) {
        v128_t chunk = wasm_v128_load((const v128_t*) ptr);
        v128_t newline = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\n'));

        int mask = wasm_i8x16_bitmask(newline);
        if (mask != 0) {
            int offset = CTZ((unsigned int) mask);
            return ptr + offset;
        }
        ptr += 16;
    }

    while (ptr < end && *ptr != '\n') {
        ptr++;
    }
    return ptr;
}

const char* edn_simd_skip_whitespace(const char* ptr, const char* end) {
    while (ptr < end) {
        if (*ptr == ';') {
            ptr++;
            ptr = edn_simd_find_newline_wasm(ptr, end);
            if (ptr < end && *ptr == '\n') {
                ptr++;
            }
            continue;
        }

        if (ptr + 16 <= end) {
            v128_t chunk = wasm_v128_load((const v128_t*) ptr);

            /* Range check for 0x09-0x0D (tab, LF, VT, FF, CR)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            v128_t shifted1 = wasm_i8x16_add(chunk, wasm_i8x16_splat(0x7F - 0x0D));
            v128_t in_range1 = wasm_i8x16_gt(shifted1, wasm_i8x16_splat(0x7F - 0x0D + 0x09 - 1));

            /* Range check for 0x1C-0x20 (FS, GS, RS, US, space)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            v128_t shifted2 = wasm_i8x16_add(chunk, wasm_i8x16_splat(0x7F - 0x20));
            v128_t in_range2 = wasm_i8x16_gt(shifted2, wasm_i8x16_splat(0x7F - 0x20 + 0x1C - 1));

            /* Individual check for comma */
            v128_t is_comma = wasm_i8x16_eq(chunk, wasm_i8x16_splat(0x2C));

            v128_t is_ws = wasm_v128_or(wasm_v128_or(in_range1, in_range2), is_comma);

            int mask = wasm_i8x16_bitmask(is_ws);
            if (mask == 0xFFFF) {
                ptr += 16;
                continue;
            }
        }

        unsigned char c = (unsigned char) *ptr;
        if (edn_is_whitespace(c)) {
            ptr++;
        } else {
            break;
        }
    }

    return ptr;
}

#elif defined(__aarch64__) || defined(_M_ARM64)

static inline const char* edn_simd_find_newline_neon(const char* ptr, const char* end) {
    /* Process 16 bytes at a time with NEON */
    while (ptr + 16 <= end) {
        uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);
        uint8x16_t newline = vceqq_u8(chunk, vdupq_n_u8('\n'));

        /* Check if we found a newline */
        uint64x2_t newline_64 = vreinterpretq_u64_u8(newline);
        uint64_t low = vgetq_lane_u64(newline_64, 0);
        uint64_t high = vgetq_lane_u64(newline_64, 1);

        if (low != 0 || high != 0) {
            /* Found newline in this chunk, find exact position */
            for (int i = 0; i < 16; i++) {
                if (ptr[i] == '\n') {
                    return ptr + i;
                }
            }
        }
        ptr += 16;
    }

    /* Scalar fallback for remaining bytes */
    while (ptr < end && *ptr != '\n') {
        ptr++;
    }
    return ptr;
}

const char* edn_simd_skip_whitespace(const char* ptr, const char* end) {
    while (ptr < end) {
        /* Check for line comment */
        if (*ptr == ';') {
            /* Use SIMD to find newline quickly */
            ptr++;
            ptr = edn_simd_find_newline_neon(ptr, end);
            if (ptr < end && *ptr == '\n') {
                ptr++; /* Skip the newline itself */
            }
            continue;
        }

        /* NEON processes 16 bytes at a time */
        if (ptr + 16 <= end) {
            uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);

            /* Range check for 0x09-0x0D (tab, LF, VT, FF, CR)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            int8x16_t shifted1 = vreinterpretq_s8_u8(vaddq_u8(chunk, vdupq_n_u8(0x7F - 0x0D)));
            uint8x16_t in_range1 = vcgtq_s8(shifted1, vdupq_n_s8(0x7F - 0x0D + 0x09 - 1));

            /* Range check for 0x1C-0x20 (FS, GS, RS, US, space)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            int8x16_t shifted2 = vreinterpretq_s8_u8(vaddq_u8(chunk, vdupq_n_u8(0x7F - 0x20)));
            uint8x16_t in_range2 = vcgtq_s8(shifted2, vdupq_n_s8(0x7F - 0x20 + 0x1C - 1));

            /* Individual check for comma */
            uint8x16_t is_comma = vceqq_u8(chunk, vdupq_n_u8(0x2C));

            uint8x16_t is_ws = vorrq_u8(vorrq_u8(in_range1, in_range2), is_comma);

            /* Check if all bytes are whitespace */
            uint64x2_t ws_64 = vreinterpretq_u64_u8(is_ws);
            uint64_t low = vgetq_lane_u64(ws_64, 0);
            uint64_t high = vgetq_lane_u64(ws_64, 1);

            if ((low & high) == 0xFFFFFFFFFFFFFFFFULL) {
                /* All 16 bytes are whitespace */
                ptr += 16;
                continue;
            }
        }

        /* Scalar fallback for remaining bytes */
        unsigned char c = (unsigned char) *ptr;
        if (edn_is_whitespace(c)) {
            ptr++;
        } else {
            break;
        }
    }

    return ptr;
}

#elif defined(__x86_64__) || defined(_M_X64)

static inline const char* edn_simd_find_newline_sse(const char* ptr, const char* end) {
    /* Process 16 bytes at a time with SSE */
    while (ptr + 16 <= end) {
        __m128i chunk = _mm_loadu_si128((const __m128i*) ptr);
        __m128i newline = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\n'));

        int mask = _mm_movemask_epi8(newline);
        if (mask != 0) {
            /* Found newline, find exact position using bit scan */
            int offset = CTZ(mask); /* Count trailing zeros */
            return ptr + offset;
        }
        ptr += 16;
    }

    /* Scalar fallback for remaining bytes */
    while (ptr < end && *ptr != '\n') {
        ptr++;
    }
    return ptr;
}

const char* edn_simd_skip_whitespace(const char* ptr, const char* end) {
    while (ptr < end) {
        /* Check for line comment */
        if (*ptr == ';') {
            /* Use SIMD to find newline quickly */
            ptr++;
            ptr = edn_simd_find_newline_sse(ptr, end);
            if (ptr < end && *ptr == '\n') {
                ptr++; /* Skip the newline itself */
            }
            continue;
        }

        /* SSE processes 16 bytes at a time */
        if (ptr + 16 <= end) {
            __m128i chunk = _mm_loadu_si128((const __m128i*) ptr);

            /* Range check for 0x09-0x0D (tab, LF, VT, FF, CR)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            __m128i shifted1 = _mm_add_epi8(chunk, _mm_set1_epi8(0x7F - 0x0D));
            __m128i in_range1 = _mm_cmpgt_epi8(shifted1, _mm_set1_epi8(0x7F - 0x0D + 0x09 - 1));

            /* Range check for 0x1C-0x20 (FS, GS, RS, US, space)
             * Remap to 0x7B-0x7F then signed compare with 0x7A */
            __m128i shifted2 = _mm_add_epi8(chunk, _mm_set1_epi8(0x7F - 0x20));
            __m128i in_range2 = _mm_cmpgt_epi8(shifted2, _mm_set1_epi8(0x7F - 0x20 + 0x1C - 1));

            /* Individual check for comma */
            __m128i is_comma = _mm_cmpeq_epi8(chunk, _mm_set1_epi8(','));

            __m128i is_ws = _mm_or_si128(_mm_or_si128(in_range1, in_range2), is_comma);

            /* Check if all bytes are whitespace */
            int mask = _mm_movemask_epi8(is_ws);
            if (mask == 0xFFFF) {
                /* All 16 bytes are whitespace */
                ptr += 16;
                continue;
            }
        }

        /* Scalar fallback for remaining bytes */
        unsigned char c = (unsigned char) *ptr;
        if (edn_is_whitespace(c)) {
            ptr++;
        } else {
            break;
        }
    }

    return ptr;
}

#else
/* Scalar fallback for other platforms */
const char* edn_simd_skip_whitespace(const char* ptr, const char* end) {
    while (ptr < end) {
        char c = *ptr;

        /* Handle line comments */
        if (c == ';') {
            /* Skip until newline or EOF */
            ptr++;
            while (ptr < end && *ptr != '\n') {
                ptr++;
            }
            if (ptr < end && *ptr == '\n') {
                ptr++; /* Skip the newline itself */
            }
            continue;
        }

        if (edn_is_whitespace((unsigned char) c)) {
            ptr++;
        } else {
            break;
        }
    }
    return ptr;
}

#endif

/* Report escapes even when the closing quote is in a later chunk. */
const char* edn_simd_find_quote(const char* ptr, const char* end, bool* out_has_backslash) {
    bool has_backslash = false;
#if (defined(__wasm__) && defined(__wasm_simd128__)) || defined(__aarch64__) || \
    defined(_M_ARM64) || defined(__x86_64__) || defined(_M_X64)
    while (end - ptr >= 16) {
#if defined(__wasm__) && defined(__wasm_simd128__)
        v128_t chunk = wasm_v128_load((const v128_t*) ptr);
        v128_t quote_v = wasm_i8x16_eq(chunk, wasm_i8x16_splat('"'));
        v128_t bs_v = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\\'));
        unsigned mask = wasm_i8x16_bitmask(wasm_v128_or(quote_v, bs_v));
#elif defined(__aarch64__) || defined(_M_ARM64)
        uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);
        uint8x16_t quote_v = vceqq_u8(chunk, vdupq_n_u8('"'));
        uint8x16_t bs_v = vceqq_u8(chunk, vdupq_n_u8('\\'));
        unsigned mask = edn_neon_movemask_u8(vorrq_u8(quote_v, bs_v));
#else
        __m128i chunk = _mm_loadu_si128((const __m128i*) ptr);
        __m128i quote_v = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('"'));
        __m128i bs_v = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\\'));
        unsigned mask = (unsigned) _mm_movemask_epi8(_mm_or_si128(quote_v, bs_v));
#endif
        if (!mask) {
            ptr += 16;
            continue;
        }
        ptr += CTZ(mask);
        if (*ptr == '"')
            break;
        has_backslash = true;
        ptr += end - ptr == 1 ? 1 : 2;
    }
#endif
    while (ptr < end && *ptr != '"') {
        if (*ptr == '\\') {
            has_backslash = true;
            ptr++;
            if (ptr == end)
                break;
        }
        ptr++;
    }
    if (out_has_backslash)
        *out_has_backslash = has_backslash;
    return ptr == end ? NULL : ptr;
}

/* SIMD digit scanning for number parsing */
#if defined(__wasm__) && defined(__wasm_simd128__)

const char* edn_simd_scan_digits(const char* ptr, const char* end) {
    while (ptr + 16 <= end) {
        v128_t chunk = wasm_v128_load((const v128_t*) ptr);

        /* Check if all bytes are digits ('0'-'9' = 0x30-0x39)
         * Remap to 0x76-0x7F then signed compare with 0x75 */
        v128_t shifted = wasm_i8x16_add(chunk, wasm_i8x16_splat(0x7F - '9'));
        v128_t is_digit = wasm_i8x16_gt(shifted, wasm_i8x16_splat(0x7F - '9' + '0' - 1));

        int mask = wasm_i8x16_bitmask(is_digit);

        if (mask == 0xFFFF) {
            ptr += 16;
            continue;
        }

        if (mask == 0) {
            return ptr;
        }

        unsigned int non_mask = (~mask) & 0xFFFF;
        int idx = CTZ(non_mask);

        return ptr + idx;
    }

    while (ptr < end) {
        unsigned char c = (unsigned char) *ptr;
        if (c < '0' || c > '9') {
            break;
        }
        ++ptr;
    }

    return ptr;
}

#elif defined(__aarch64__) || defined(_M_ARM64)

const char* edn_simd_scan_digits(const char* ptr, const char* end) {
    /* Process 16 bytes at a time with NEON */
    while (ptr + 16 <= end) {
        uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);

        /* Check if all bytes are digits ('0'-'9' = 0x30-0x39)
         * Remap to 0x76-0x7F then signed compare with 0x75 */
        int8x16_t shifted = vreinterpretq_s8_u8(vaddq_u8(chunk, vdupq_n_u8(0x7F - '9')));
        uint8x16_t is_digit = vcgtq_s8(shifted, vdupq_n_s8(0x7F - '9' + '0' - 1));

        /* Build a 16-bit mask: bit i == 1 → byte i is a digit */
        uint16_t mask = edn_neon_movemask_u8(is_digit);

        if (mask == 0xFFFFu) {
            /* All 16 bytes are digits */
            ptr += 16;
            continue;
        }

        if (mask == 0u) {
            /* First byte is already non-digit */
            return ptr;
        }

        /* Some digits, then a non-digit: find the first non-digit */
        unsigned int non_mask = (~mask) & 0xFFFFu;
        int idx = CTZ(non_mask); /* index of first 0 bit (non-digit) */

        return ptr + idx;
    }

    while (ptr < end) {
        unsigned char c = (unsigned char) *ptr;
        if (c < '0' || c > '9') {
            break;
        }
        ++ptr;
    }

    return ptr;
}

#elif defined(__x86_64__) || defined(_M_X64)

const char* edn_simd_scan_digits(const char* ptr, const char* end) {
    /* Process 16 bytes at a time with SSE */
    while (ptr + 16 <= end) {
        __m128i chunk = _mm_loadu_si128((const __m128i*) ptr);

        /* Check if all bytes are digits ('0'-'9' = 0x30-0x39)
         * Remap to 0x76-0x7F then signed compare with 0x75 */
        __m128i shifted = _mm_add_epi8(chunk, _mm_set1_epi8(0x7F - '9'));
        __m128i is_digit = _mm_cmpgt_epi8(shifted, _mm_set1_epi8(0x7F - '9' + '0' - 1));

        int mask = _mm_movemask_epi8(is_digit);
        if (mask == 0xFFFF) {
            /* All 16 bytes are digits */
            ptr += 16;
        } else {
            /* Found non-digit, find exact position */
            int offset = CTZ(~mask);
            return ptr + offset;
        }
    }

    /* Scalar fallback for remaining bytes */
    while (ptr < end && *ptr >= '0' && *ptr <= '9') {
        ptr++;
    }
    return ptr;
}

#else

const char* edn_simd_scan_digits(const char* ptr, const char* end) {
    while (ptr < end && *ptr >= '0' && *ptr <= '9') {
        ptr++;
    }
    return ptr;
}

#endif

edn_identifier_scan_result_t edn_simd_scan_identifier(const char* ptr, const char* end) {
    edn_identifier_scan_result_t result = {0};
    bool prev_was_colon = false;

#if (defined(__wasm__) && defined(__wasm_simd128__)) || defined(__aarch64__) || defined(_M_ARM64)
    /* Only inspect whole blocks known to belong to the identifier. A potential
     * delimiter leaves the block to the scalar loop, so later tokens cannot
     * contribute a slash or adjacent colons. */
    while (end - ptr >= 16) {
#if defined(__wasm__) && defined(__wasm_simd128__)
        v128_t chunk = wasm_v128_load((const v128_t*) ptr);

        v128_t is_slash = wasm_i8x16_eq(chunk, wasm_i8x16_splat('/'));
        v128_t is_colon = wasm_i8x16_eq(chunk, wasm_i8x16_splat(':'));

        v128_t is_control = wasm_u8x16_lt(chunk, wasm_i8x16_splat(0x20));

        v128_t is_space = wasm_i8x16_eq(chunk, wasm_i8x16_splat(' '));
        v128_t is_quote = wasm_i8x16_eq(chunk, wasm_i8x16_splat('"'));
        v128_t is_lparen = wasm_i8x16_eq(chunk, wasm_i8x16_splat('('));
        v128_t is_rparen = wasm_i8x16_eq(chunk, wasm_i8x16_splat(')'));
        v128_t is_comma = wasm_i8x16_eq(chunk, wasm_i8x16_splat(','));
        v128_t is_semi = wasm_i8x16_eq(chunk, wasm_i8x16_splat(';'));
        v128_t is_at = wasm_i8x16_eq(chunk, wasm_i8x16_splat('@'));
        v128_t is_lbracket = wasm_i8x16_eq(chunk, wasm_i8x16_splat('['));
        v128_t is_backslash = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\\'));
        v128_t is_rbracket = wasm_i8x16_eq(chunk, wasm_i8x16_splat(']'));
        v128_t is_caret = wasm_i8x16_eq(chunk, wasm_i8x16_splat('^'));
        v128_t is_backtick = wasm_i8x16_eq(chunk, wasm_i8x16_splat('`'));
        v128_t is_lbrace = wasm_i8x16_eq(chunk, wasm_i8x16_splat('{'));
        v128_t is_rbrace = wasm_i8x16_eq(chunk, wasm_i8x16_splat('}'));
        v128_t is_tilde = wasm_i8x16_eq(chunk, wasm_i8x16_splat('~'));

        v128_t delim_low = wasm_v128_or(wasm_v128_or(is_control, is_space), is_quote);

        v128_t delim_mid1 =
            wasm_v128_or(wasm_v128_or(is_lparen, is_rparen), wasm_v128_or(is_comma, is_semi));

        v128_t delim_mid2 =
            wasm_v128_or(wasm_v128_or(is_at, is_lbracket), wasm_v128_or(is_backslash, is_rbracket));

        v128_t delim_high =
            wasm_v128_or(wasm_v128_or(is_caret, is_backtick),
                         wasm_v128_or(wasm_v128_or(is_lbrace, is_rbrace), is_tilde));

        v128_t delim =
            wasm_v128_or(wasm_v128_or(delim_low, delim_mid1), wasm_v128_or(delim_mid2, delim_high));

        if (wasm_v128_any_true(delim))
            break;
        unsigned slash_mask = wasm_i8x16_bitmask(is_slash);
        unsigned colon_mask = wasm_i8x16_bitmask(is_colon);
#else
        uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);

        uint8x16_t is_slash = vceqq_u8(chunk, vdupq_n_u8('/'));

        uint8x16_t is_colon = vceqq_u8(chunk, vdupq_n_u8(':'));

        uint8x16_t is_control = vcltq_u8(chunk, vdupq_n_u8(0x20));

        uint8x16_t is_space = vceqq_u8(chunk, vdupq_n_u8(' '));
        uint8x16_t is_quote = vceqq_u8(chunk, vdupq_n_u8('"'));
        uint8x16_t is_lparen = vceqq_u8(chunk, vdupq_n_u8('('));
        uint8x16_t is_rparen = vceqq_u8(chunk, vdupq_n_u8(')'));
        uint8x16_t is_comma = vceqq_u8(chunk, vdupq_n_u8(','));

        uint8x16_t is_semi = vceqq_u8(chunk, vdupq_n_u8(';'));
        uint8x16_t is_at = vceqq_u8(chunk, vdupq_n_u8('@'));
        uint8x16_t is_lbracket = vceqq_u8(chunk, vdupq_n_u8('['));
        uint8x16_t is_backslash = vceqq_u8(chunk, vdupq_n_u8('\\'));
        uint8x16_t is_rbracket = vceqq_u8(chunk, vdupq_n_u8(']'));
        uint8x16_t is_caret = vceqq_u8(chunk, vdupq_n_u8('^'));
        uint8x16_t is_backtick = vceqq_u8(chunk, vdupq_n_u8('`'));
        uint8x16_t is_lbrace = vceqq_u8(chunk, vdupq_n_u8('{'));
        uint8x16_t is_rbrace = vceqq_u8(chunk, vdupq_n_u8('}'));
        uint8x16_t is_tilde = vceqq_u8(chunk, vdupq_n_u8('~'));

        uint8x16_t delim_low = vorrq_u8(vorrq_u8(is_control, is_space), is_quote);

        uint8x16_t delim_mid1 =
            vorrq_u8(vorrq_u8(is_lparen, is_rparen), vorrq_u8(is_comma, is_semi));

        uint8x16_t delim_mid2 =
            vorrq_u8(vorrq_u8(is_at, is_lbracket), vorrq_u8(is_backslash, is_rbracket));

        uint8x16_t delim_high = vorrq_u8(vorrq_u8(is_caret, is_backtick),
                                         vorrq_u8(vorrq_u8(is_lbrace, is_rbrace), is_tilde));

        uint8x16_t delim =
            vorrq_u8(vorrq_u8(delim_low, delim_mid1), vorrq_u8(delim_mid2, delim_high));

        if (vmaxvq_u8(delim))
            break;
        unsigned slash_mask = edn_neon_movemask_u8(is_slash);
        unsigned colon_mask = edn_neon_movemask_u8(is_colon);
#endif
        if (!result.first_slash && slash_mask)
            result.first_slash = ptr + CTZ(slash_mask);
        if ((prev_was_colon && (colon_mask & 1)) || (colon_mask & (colon_mask >> 1)))
            result.has_adjacent_colons = true;
        prev_was_colon = (colon_mask & 0x8000) != 0;
        ptr += 16;
    }
#endif

    while (ptr < end && !is_identifier_end((unsigned char) *ptr)) {
        if (prev_was_colon && *ptr == ':')
            result.has_adjacent_colons = true;
        prev_was_colon = *ptr == ':';
        if (*ptr == '/' && !result.first_slash)
            result.first_slash = ptr;
        ptr++;
    }
    result.end = ptr;
    return result;
}
