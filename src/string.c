/**
 * EDN.C - String parsing with lazy decoding
 * 
 * Zero-copy string scanning with SIMD acceleration for quote/backslash detection.
 * Escape sequences decoded on-demand via edn_string_get() API.
 * Supports: \", \\, \n, \t, \r, \f, \b, \uXXXX (Unicode BMP, UTF-8 encoded).
 *
 * Text Block Parsing (Experimental Feature, requires EDN_ENABLE_EXPERIMENTAL_EXTENSION):
 *
 * This module also implements Java-style text blocks with automatic indentation stripping,
 * providing a convenient way to embed multi-line string literals in EDN documents.
 *
 * Syntax Rules:
 *   - Opening delimiter: """ followed by a mandatory newline character
 *   - Closing delimiter: """ (may be on its own line or after content)
 *   - Content: Any characters between delimiters
 *   - Escape sequence: Only \""" is recognized (unescapes to """)
 *
 * Common indentation is the minimum across non-blank lines and the closing
 * delimiter, including when the delimiter is on a line of its own.
 *
 * Trailing Newline Behavior:
 *   - If closing """ is on its own line: trailing newline IS added to output
 *   - If closing """ follows content: trailing newline is NOT added
 *
 * Whitespace Handling:
 *   - Leading whitespace: stripped according to minimum indentation
 *   - Trailing whitespace: always removed from each line
 *   - Blank lines: preserved in output (but trailing spaces removed)
 *
 * Performance Optimizations:
 *   - SIMD-accelerated whitespace scanning (NEON on ARM64, SSE on x86_64)
 *   - SIMD-accelerated content scanning for special characters (\, ", \n)
 *
 * Example:
 *   Input:  """
 *           SELECT * FROM "users"
 *           WHERE age > 21
 *           """
 *   Output: "SELECT * FROM "users"\nWHERE age > 21\n"
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "edn_internal.h"
#include "simd_internal.h"

/**
 * Decode single escape sequence from string.
 * 
 * Handles: \", \\, \n, \t, \r, \f, \b, \uXXXX (Unicode).
 * Unicode escapes (\uXXXX) are converted to UTF-8 encoding (1-3 bytes).
 * Surrogate pairs (0xD800-0xDFFF) are rejected.
 * 
 * Updates *ptr past the escape sequence, appends decoded bytes to *out.
 * Returns false on invalid escape or malformed Unicode.
 */
static bool decode_escape_sequence(const char** ptr, const char* end, char** out) {
    const char* p = *ptr;

    if (p >= end) {
        return false;
    }

    char c = *p++;

    switch (c) {
        case '"':
            *(*out)++ = '"';
            break;
        case '\\':
            *(*out)++ = '\\';
            break;
        case 'n':
            *(*out)++ = '\n';
            break;
        case 't':
            *(*out)++ = '\t';
            break;
        case 'r':
            *(*out)++ = '\r';
            break;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        /* This is extension to standard EDN specification
         * probably should be behind feature flag */
        case 'f':
            *(*out)++ = '\f';
            break;
        case 'b':
            *(*out)++ = '\b';
            break;
        case 'u': {
            if (p + 4 > end) {
                return false;
            }

            uint32_t codepoint = 0;
            for (int i = 0; i < 4; i++) {
                char h = *p++;
                uint32_t digit;
                if (h >= '0' && h <= '9') {
                    digit = h - '0';
                } else if (h >= 'a' && h <= 'f') {
                    digit = 10 + (h - 'a');
                } else if (h >= 'A' && h <= 'F') {
                    digit = 10 + (h - 'A');
                } else {
                    return false;
                }
                codepoint = (codepoint << 4) | digit;
            }

            if (codepoint <= 0x7F) {
                *(*out)++ = (char) codepoint;
            } else if (codepoint <= 0x7FF) {
                *(*out)++ = (char) (0xC0 | (codepoint >> 6));
                *(*out)++ = (char) (0x80 | (codepoint & 0x3F));
            } else {
                if (codepoint >= 0xD800 && codepoint <= 0xDFFF) {
                    return false;
                }
                *(*out)++ = (char) (0xE0 | (codepoint >> 12));
                *(*out)++ = (char) (0x80 | ((codepoint >> 6) & 0x3F));
                *(*out)++ = (char) (0x80 | (codepoint & 0x3F));
            }
            break;
        }
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7': {
            /* Octal escape: \N, \NN, or \NNN (1-3 octal digits, max 0377 = 255) */
            uint32_t codepoint = c - '0';

            /* Try to read up to 2 more octal digits */
            for (int i = 0; i < 2 && p < end; i++) {
                char next = *p;
                if (next >= '0' && next <= '7') {
                    uint32_t new_value = (codepoint << 3) | (next - '0');
                    /* Octal escapes are limited to 0-377 (0-255) */
                    if (new_value > 255) {
                        break;
                    }
                    codepoint = new_value;
                    p++;
                } else {
                    break;
                }
            }

            /* Octal escapes produce a single byte (0-255) */
            *(*out)++ = (char) codepoint;
            break;
        }
#endif /* EDN_ENABLE_CLOJURE_EXTENSION */
        default:
            return false;
    }

    *ptr = p;
    return true;
}

/**
 * Decode escaped string into arena-allocated buffer.
 * 
 * Processes escape sequences: \", \\, \n, \t, \r, \f, \b, \NNN, \uXXXX.
 * Octal and unicode escapes converted to UTF-8 (output may be shorter than input).
 * 
 * Returns: Null-terminated decoded string, or NULL on invalid escape.
 */
char* edn_decode_string(edn_arena_t* arena, const char* data, size_t length) {
    return edn_decode_string_with_length(arena, data, length, NULL);
}

char* edn_decode_string_with_length(edn_arena_t* arena, const char* data, size_t length,
                                    size_t* decoded_length) {
    if (decoded_length) {
        *decoded_length = 0;
    }
    char* decoded = edn_arena_alloc(arena, length + 1);
    if (!decoded) {
        return NULL;
    }

    const char* ptr = data;
    const char* end = data + length;
    char* out = decoded;

    while (ptr < end) {
        if (*ptr == '\\') {
            ptr++;
            if (!decode_escape_sequence(&ptr, end, &out)) {
                return NULL;
            }
        } else {
            *out++ = *ptr++;
        }
    }

    *out = '\0';
    if (decoded_length) {
        *decoded_length = (size_t) (out - decoded);
    }
    return decoded;
}

/**
 * Find the first invalid escape sequence in raw string content.
 *
 * Returns: Pointer to its backslash, or NULL if every escape is valid.
 */
static const char* find_invalid_escape(const char* ptr, const char* end) {
    while ((ptr = memchr(ptr, '\\', (size_t) (end - ptr))) != NULL) {
        /* Inner loop: back-to-back escapes need no search */
        do {
            const char* escape = ptr++;
            char scratch[4]; /* An escape decodes to at most 3 bytes */
            char* out = scratch;
            if (!decode_escape_sequence(&ptr, end, &out)) {
                return escape;
            }
        } while (ptr < end && *ptr == '\\');
    }
    return NULL;
}

/**
 * Read a string value from the parser.
 *
 * Handles both regular strings and text blocks (when EDN_ENABLE_EXPERIMENTAL_EXTENSION is enabled).
 * Uses SIMD-accelerated scanning for quote/backslash detection.
 * Escape sequences are validated here, but decoded lazily - only when edn_string_get() is called.
 *
 * Returns: Parsed string value, or NULL on error.
 */
edn_value_t* edn_read_string(edn_parser_t* parser) {
    const char* value_start = parser->current;

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* Check for text block pattern: """\n */
    if (parser->end - parser->current >= 4 && parser->current[0] == '"' &&
        parser->current[1] == '"' && parser->current[2] == '"' && parser->current[3] == '\n') {
        return edn_parse_text_block(parser);
    }
#endif

    const char* ptr = parser->current + 1;
    bool has_escapes = false;
    const char* closing_quote = edn_simd_find_quote(ptr, parser->end, &has_escapes);

    if (!closing_quote) {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_STRING, "Unterminated string", value_start,
                             parser->end);
        return NULL;
    }

    return edn_finish_string(parser, closing_quote, has_escapes);
}

edn_value_t* edn_finish_string(edn_parser_t* parser, const char* closing_quote, bool has_escapes) {
    const char* value_start = parser->current;
    const char* start = value_start + 1;
    const char* invalid_escape = has_escapes ? find_invalid_escape(start, closing_quote) : NULL;
    if (invalid_escape) {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_STRING, "Invalid escape sequence in string",
                             invalid_escape, invalid_escape + 2);
        return NULL;
    }

    edn_value_t* value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY, "Out of memory allocating string",
                             value_start, closing_quote + 1);
        return NULL;
    }

    value->type = EDN_TYPE_STRING;
    value->as.string.data = start;
    edn_string_set_length(value, closing_quote - start);
    edn_string_set_has_escapes(value, has_escapes);
    value->as.string.decoded = NULL;
    value->as.string.decoded_length = 0;
    value->arena = parser->arena;
    value->source_start = value_start - parser->input;
    value->source_end = (closing_quote + 1) - parser->input;

    parser->current = closing_quote + 1;

    return value;
}

/*
 * =============================================================================
 * Text Block Parsing (EDN_ENABLE_EXPERIMENTAL_EXTENSION)
 * =============================================================================
 */

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION

typedef struct {
    const char* start;
    size_t length;
    size_t escapes;
    bool terminal;
} text_block_line_t;

#if defined(__wasm__) && defined(__wasm_simd128__)

static inline const char* simd_scan_line_content(const char* ptr, const char* end) {
    while (end - ptr >= 16) {
        v128_t chunk = wasm_v128_load((const v128_t*) ptr);
        v128_t is_newline = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\n'));
        v128_t is_quote = wasm_i8x16_eq(chunk, wasm_i8x16_splat('"'));
        v128_t is_backslash = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\\'));

        v128_t specials = wasm_v128_or(wasm_v128_or(is_newline, is_quote), is_backslash);
        int mask = wasm_i8x16_bitmask(specials);

        if (mask != 0) {
            int offset = CTZ((unsigned int) mask);
            return ptr + offset;
        }
        ptr += 16;
    }
    return ptr;
}

#elif defined(__aarch64__) || defined(_M_ARM64)

static inline const char* simd_scan_line_content(const char* ptr, const char* end) {
    while (end - ptr >= 16) {
        uint8x16_t chunk = vld1q_u8((const uint8_t*) ptr);
        uint8x16_t is_newline = vceqq_u8(chunk, vdupq_n_u8('\n'));
        uint8x16_t is_quote = vceqq_u8(chunk, vdupq_n_u8('"'));
        uint8x16_t is_backslash = vceqq_u8(chunk, vdupq_n_u8('\\'));

        uint8x16_t specials = vorrq_u8(vorrq_u8(is_newline, is_quote), is_backslash);
        uint16_t mask = edn_neon_movemask_u8(specials);

        if (mask != 0) {
            int offset = CTZ((unsigned int) mask);
            return ptr + offset;
        }
        ptr += 16;
    }
    return ptr;
}

#elif defined(__x86_64__) || defined(_M_X64)

static inline const char* simd_scan_line_content(const char* ptr, const char* end) {
    while (end - ptr >= 16) {
        __m128i chunk = _mm_loadu_si128((const __m128i*) ptr);
        __m128i is_newline = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\n'));
        __m128i is_quote = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('"'));
        __m128i is_backslash = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\\'));

        __m128i specials = _mm_or_si128(_mm_or_si128(is_newline, is_quote), is_backslash);
        int mask = _mm_movemask_epi8(specials);

        if (mask != 0) {
            int offset = CTZ((unsigned int) mask);
            return ptr + offset;
        }
        ptr += 16;
    }
    return ptr;
}

#else

static inline const char* simd_scan_line_content(const char* ptr, const char* end) {
    (void) end;
    return ptr;
}

#endif

static inline bool text_block_escape(const char* p, const char* end) {
    return *p == '\\' && end - p >= 4 && p[1] == '"' && p[2] == '"' && p[3] == '"';
}

static bool edn_parse_text_block_line(edn_parser_t* parser, text_block_line_t* line,
                                      size_t* min_indent) {
    const char* line_start = parser->current;
    const char* end = parser->end;
    const char* p = line_start;

#if defined(__wasm__) && defined(__wasm_simd128__)
    while (end - p >= 16) {
        v128_t chunk = wasm_v128_load((const v128_t*) p);
        v128_t is_space = wasm_i8x16_eq(chunk, wasm_i8x16_splat(' '));
        v128_t is_tab = wasm_i8x16_eq(chunk, wasm_i8x16_splat('\t'));
        v128_t is_ws = wasm_v128_or(is_space, is_tab);
        int mask = wasm_i8x16_bitmask(is_ws);

        if (mask == 0xFFFF) {
            p += 16;
        } else if (mask == 0) {
            break;
        } else {
            int offset = CTZ((unsigned int) (~mask & 0xFFFF));
            p += offset;
            break;
        }
    }
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(__x86_64__) || defined(_M_X64)
    while (end - p >= 16) {
#if defined(__aarch64__) || defined(_M_ARM64)
        uint8x16_t chunk = vld1q_u8((const uint8_t*) p);
        uint8x16_t is_space = vceqq_u8(chunk, vdupq_n_u8(' '));
        uint8x16_t is_tab = vceqq_u8(chunk, vdupq_n_u8('\t'));
        uint8x16_t is_ws = vorrq_u8(is_space, is_tab);
        uint16_t mask = edn_neon_movemask_u8(is_ws);

        if (mask == 0xFFFF) {
            /* All 16 bytes are whitespace, continue scanning */
            p += 16;
        } else if (mask == 0) {
            /* No whitespace found in this chunk, stop SIMD scanning */
            break;
        } else {
            /* Mixed whitespace and non-whitespace, find first non-whitespace byte */
            int offset = CTZ((unsigned int) (~mask & 0xFFFF));
            p += offset;
            break;
        }
#else /* x86_64 */
        __m128i chunk = _mm_loadu_si128((const __m128i*) p);
        __m128i is_space = _mm_cmpeq_epi8(chunk, _mm_set1_epi8(' '));
        __m128i is_tab = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\t'));
        __m128i is_ws = _mm_or_si128(is_space, is_tab);
        int mask = _mm_movemask_epi8(is_ws);

        if (mask == 0xFFFF) {
            /* All 16 bytes are whitespace, continue scanning */
            p += 16;
        } else if (mask == 0) {
            /* No whitespace found in this chunk, stop SIMD scanning */
            break;
        } else {
            /* Mixed whitespace and non-whitespace, find first non-whitespace byte */
            int offset = CTZ((unsigned int) (~mask & 0xFFFF));
            p += offset;
            break;
        }
#endif
    }
#endif

    /* Scalar tail: process remaining bytes one at a time */
    while (p < end && (*p == ' ' || *p == '\t')) {
        p++;
    }

    const char* content_start = p;
    size_t escapes = 0;
    p = simd_scan_line_content(p, end);
    while (p < end) {
        if (text_block_escape(p, end)) {
            escapes++;
            p += 4;
            continue;
        }

        bool terminal = *p == '"' && end - p >= 3 && p[1] == '"' && p[2] == '"';
        if (*p == '\n' || terminal) {
            size_t indent = (size_t) (content_start - line_start);
            if ((p != content_start || terminal) && indent < *min_indent)
                *min_indent = indent;

            const char* trimmed = p;
            while (trimmed > content_start && (trimmed[-1] == ' ' || trimmed[-1] == '\t'))
                trimmed--;

            line->start = line_start;
            line->length = p == content_start ? 0 : (size_t) (trimmed - line_start);
            line->escapes = escapes;
            line->terminal = terminal;
            parser->current = p + (terminal ? 3 : 1);
            return true;
        }
        p++;
    }

    edn_parser_set_error(parser, EDN_ERROR_INVALID_STRING,
                         "Unterminated text block (EOF during line parsing)", line_start,
                         parser->end);
    return false;
}

edn_value_t* edn_parse_text_block(edn_parser_t* parser) {
    const char* value_start = parser->current;

    /* Skip opening delimiter (""") and mandatory newline character */
    parser->current += 4;

    /* Allocate initial line buffer (grows exponentially as needed) */
    size_t lines_capacity = 16; /* Initial capacity: 16 lines */
    text_block_line_t* lines = malloc(lines_capacity * sizeof(text_block_line_t));
    if (!lines) {
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                             "Out of memory allocating line buffer", value_start, parser->current);
        return NULL;
    }

    size_t line_count = 0;
    size_t min_indent = SIZE_MAX;
    size_t nonblank_count = 0;
    size_t total_len = 0;
    bool any_escapes = false;

    while (true) {
        /* Hard cap on line count: prevents heap exhaustion from attacker input
         * that supplies a multi-megabyte text block of empty lines. */
        if (line_count >= EDN_TEXT_BLOCK_MAX_LINES) {
            free(lines);
            edn_parser_set_error(parser, EDN_ERROR_INVALID_STRING,
                                 "Text block exceeds maximum line count", value_start,
                                 parser->current);
            return NULL;
        }

        /* Grow line buffer if we've reached capacity (double the size) */
        if (line_count >= lines_capacity) {
            size_t new_capacity = lines_capacity * 2;
            /* Guard against capacity overflow */
            if (new_capacity < lines_capacity ||
                new_capacity > SIZE_MAX / sizeof(text_block_line_t)) {
                free(lines);
                edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                     "Text block line capacity overflow", value_start,
                                     parser->current);
                return NULL;
            }
            text_block_line_t* new_lines = realloc(lines, new_capacity * sizeof(text_block_line_t));
            if (!new_lines) {
                free(lines);
                edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                     "Out of memory growing line buffer", value_start,
                                     parser->current);
                return NULL;
            }
            lines = new_lines;
            lines_capacity = new_capacity;
        }

        text_block_line_t* line = &lines[line_count];
        if (!edn_parse_text_block_line(parser, line, &min_indent)) {
            free(lines);
            return NULL;
        }

        if (line->length)
            nonblank_count++;
        total_len += line->length - line->escapes;
        any_escapes |= line->escapes != 0;
        line_count++;
        if (line->terminal)
            break;
    }

    /* Only non-blank lines contribute indentation. Every line except the last
     * contributes a newline, even when it contains only whitespace. */
    total_len -= nonblank_count * min_indent;
    total_len += line_count - 1;
    char* result = edn_arena_alloc(parser->arena, total_len + 1);
    if (!result) {
        free(lines);
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                             "Out of memory allocating result string", value_start,
                             parser->current);
        return NULL;
    }

    char* dst = result;
    for (size_t i = 0; i < line_count; i++) {
        const text_block_line_t* line = &lines[i];
        if (i)
            *dst++ = '\n';
        if (!line->length)
            continue;

        const char* src = line->start + min_indent;
        const char* end = line->start + line->length;
        if (!line->escapes) {
            memcpy(dst, src, (size_t) (end - src));
            dst += end - src;
        } else {
            while (src < end) {
                if (text_block_escape(src, end))
                    src++;
                *dst++ = *src++;
            }
        }
    }
    *dst = '\0';
    free(lines);

    edn_value_t* value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                             "Out of memory allocating text block value", value_start,
                             parser->current);
        return NULL;
    }

    value->type = EDN_TYPE_STRING;
    value->as.string.data = result;
    edn_string_set_length(value, total_len);
    edn_string_set_has_escapes(value, any_escapes);
    value->as.string.decoded = result; /* Text blocks are already decoded */
    value->as.string.decoded_length = total_len;
    value->arena = parser->arena;
    value->source_start = value_start - parser->input;
    value->source_end = parser->current - parser->input;

    return value;
}

#endif /* EDN_ENABLE_EXPERIMENTAL_EXTENSION */
