/**
 * EDN.C - Internal header
 * 
 * Internal data structures and helper functions.
 */

#ifndef EDN_INTERNAL_H
#define EDN_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "edn.h"

/* Arena allocator constants and structures */
#define ARENA_INITIAL_SIZE (16 * 1024) /* Start with 16KB for small documents */
#define ARENA_MEDIUM_SIZE (64 * 1024)  /* 64KB blocks */
#define ARENA_LARGE_SIZE (256 * 1024)  /* 256KB for large documents */

/* Built-in default max nesting depth used when caller passes 0/NULL options. */
#define EDN_DEFAULT_MAX_DEPTH 1024u

/* Hard cap on text-block lines: prevents O(N) heap exhaustion from attacker input. */
#define EDN_TEXT_BLOCK_MAX_LINES (1u << 20)

/* Arena block structure - exposed for inline allocation */
typedef struct arena_block {
    struct arena_block* next;
    size_t used;
    size_t capacity;
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4200)
#endif
    uint8_t data[];
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
} arena_block_t;

/* Arena allocator structure - exposed for inline allocation */
struct edn_arena {
    arena_block_t* current;
    arena_block_t* first;
    size_t next_block_size;
    size_t retention_limit; /* Zero for independently owned trees. */
};

struct edn_context {
    edn_arena_t* arena;
    bool reading;
};

typedef struct edn_arena edn_arena_t;

/**
 * Line terminator detection mode.
 *
 * Determines which characters/sequences are recognized as line terminators.
 */
typedef enum {
    /**
     * LF only mode (default, fastest)
     * Recognizes: \n (0x0A)
     * Used by: Unix, Linux, macOS
     */
    NEWLINE_MODE_LF = 0,

    /**
     * CRLF-aware mode (Windows-compatible)
     * Recognizes: \n (0x0A), \r\n (0x0D 0x0A)
     * Special handling: \r\n is treated as ONE line terminator at the \n position
     * Note: Standalone \r is NOT recognized (use NEWLINE_MODE_ANY for that)
     */
    NEWLINE_MODE_CRLF_AWARE = 1,

    /**
     * Any ASCII mode
     * Recognizes: \n (0x0A), \r (0x0D)
     * Note: \r\n will be counted as TWO terminators
     * Used by: Old Mac OS (CR), or when you want to count both separately
     */
    NEWLINE_MODE_ANY_ASCII = 2,

    /**
     * Universal mode (all Unicode line terminators)
     * Recognizes:
     *   - \n (LF, 0x0A)
     *   - \r\n (CRLF, 0x0D 0x0A) - counted as ONE at \n position
     *   - \r (CR, 0x0D) - only if not followed by \n
     *   - \u0085 (NEL, Next Line: 0xC2 0x85 in UTF-8)
     *   - \u2028 (LS, Line Separator: 0xE2 0x80 0xA8 in UTF-8)
     *   - \u2029 (PS, Paragraph Separator: 0xE2 0x80 0xA9 in UTF-8)
     */
    NEWLINE_MODE_UNICODE = 3
} newline_mode_t;

/**
 * Structure to hold newline positions.
 *
 * Fields:
 *   - offsets: Array of byte offsets where newlines occur
 *   - count: Number of newlines found
 *   - capacity: Allocated capacity (internal use)
 *   - arena: Arena allocator for memory management (internal use)
 */
typedef struct {
    size_t* offsets;    /* Array of newline positions (byte offsets) */
    size_t count;       /* Number of newlines found */
    size_t capacity;    /* Allocated capacity (internal) */
    edn_arena_t* arena; /* Arena allocator for memory management */
} newline_positions_t;

/**
 * Position in a document (line and column).
 *
 * Both line and column are 1-indexed (first line is 1, first column is 1).
 *
 * Fields:
 *   - line: Line number (1-indexed)
 *   - column: Column number (1-indexed, byte offset from start of line)
 *   - byte_offset: Absolute byte offset in the document
 */
typedef struct {
    size_t line;        /* Line number (1-indexed) */
    size_t column;      /* Column number (1-indexed, byte offset from line start) */
    size_t byte_offset; /* Absolute byte offset in document */
} document_position_t;

/**
 * Find all newline positions in a UTF-8 string (LF only, default mode).
 *
 * This is equivalent to newline_find_all_ex(data, length, NEWLINE_MODE_LF, arena).
 * Only recognizes \n (0x0A) as a line terminator.
 *
 * This function scans the input string using SIMD acceleration when available
 * and returns all positions where '\n' (0x0A) characters are found.
 *
 * Parameters:
 *   - data: Pointer to UTF-8 string data
 *   - length: Length of string in bytes
 *   - arena: Arena allocator for memory management
 *
 * Returns:
 *   - Pointer to newline_positions_t structure (freed when arena is destroyed)
 *   - NULL on allocation failure
 */
newline_positions_t* newline_find_all(const char* data, size_t length, edn_arena_t* arena);

/**
 * Find all line terminators in a UTF-8 string with configurable mode.
 *
 * This function allows you to specify which line terminators to recognize.
 *
 * Parameters:
 *   - data: Pointer to UTF-8 string data
 *   - length: Length of string in bytes
 *   - mode: Line terminator detection mode
 *   - arena: Arena allocator for memory management
 *
 * Returns:
 *   - Pointer to newline_positions_t structure
 *   - NULL on allocation failure
 *
 * Examples:
 *   // Unix/Linux/macOS (LF only) - fastest
 *   positions = newline_find_all_ex(text, len, NEWLINE_MODE_LF, arena);
 *
 *   // Windows (CRLF-aware, treats \r\n as one terminator)
 *   positions = newline_find_all_ex(text, len, NEWLINE_MODE_CRLF_AWARE, arena);
 *
 *   // Old Mac or count CR and LF separately
 *   positions = newline_find_all_ex(text, len, NEWLINE_MODE_ANY_ASCII, arena);
 *
 *   // All Unicode line terminators
 *   positions = newline_find_all_ex(text, len, NEWLINE_MODE_UNICODE, arena);
 */
newline_positions_t* newline_find_all_ex(const char* data, size_t length, newline_mode_t mode,
                                         edn_arena_t* arena);

/**
 * Create a newline_positions_t structure with preallocated capacity.
 *
 * Parameters:
 *   - initial_capacity: Initial capacity for offsets array
 *   - arena: Arena allocator for memory management
 *
 * Returns:
 *   - Pointer to newline_positions_t structure
 *   - NULL on allocation failure
 */
newline_positions_t* newline_positions_create(size_t initial_capacity, edn_arena_t* arena);

/**
 * Get line and column position for a given byte offset.
 *
 * Uses binary search to find the appropriate line in O(log n) time,
 * where n is the number of newlines in the document.
 *
 * Both line and column are 1-indexed (first line is 1, first column is 1).
 * The column represents the byte offset from the start of the line.
 */
bool newline_get_position(const newline_positions_t* positions, size_t byte_offset,
                          document_position_t* out_position);

/* Map entry structure for key-value pairs */
typedef struct {
    edn_value_t* key;
    edn_value_t* value;
} edn_map_entry_t;

enum { EDN_LINEAR_THRESHOLD = 16 };

typedef struct {
    size_t capacity;
} edn_collection_index_t;

/* Slots hold one-based positions so zero can mark an empty slot. */
static inline size_t edn_index_slot(const edn_collection_index_t* index, size_t count,
                                    size_t slot) {
    return count <= UINT16_MAX ? ((const uint16_t*) (index + 1))[slot]
                               : ((const size_t*) (index + 1))[slot];
}

typedef struct {
    const char* namespace;
    size_t ns_length;
    const char* name;
    size_t name_length;
} edn_name_t;

/* Internal value structure */
struct edn_value {
    edn_type_t type;
    uint32_t cached_hash; /* Index fingerprint, zero until computed. */
    size_t source_start;  /* Byte offset where this value started in input */
    size_t source_end;    /* Byte offset where this value ended in input */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    edn_value_t* metadata;
#endif
    union {
        bool boolean;
        int64_t integer;
        struct {
            const char*
                digits; /* Pointer to digit string in input buffer (zero-copy, may contain underscores) */
            size_t length; /* Number of characters in digit string (including underscores) */
            bool negative; /* Sign bit */
            uint8_t radix; /* Number base (2-36, default 10) */
            char* cleaned; /* Lazy-cleaned string without underscores (NULL until needed) */
        } bigint;
        double floating;
        struct {
            const char*
                decimal; /* Pointer to decimal string in input buffer (zero-copy, may contain underscores) */
            size_t length; /* Number of characters in decimal string (including underscores) */
            bool negative; /* Sign bit */
            char* cleaned; /* Lazy-cleaned string without underscores (NULL until needed) */
        } bigdec;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        struct {
            int64_t numerator;
            int64_t denominator;
        } ratio;
        struct {
            const char* numerator;   /* Pointer to numerator digits in input buffer (zero-copy) */
            size_t numer_length;     /* Length of numerator digit string */
            bool numer_negative;     /* Sign of numerator */
            const char* denominator; /* Pointer to denominator digits in input buffer (zero-copy) */
            size_t denom_length;     /* Length of denominator digit string */
        } bigratio;
#endif
        uint32_t character; /* Unicode codepoint */
        struct {
            const char* data;          /* Pointer to string content in input buffer (zero-copy) */
            uint64_t length_and_flags; /* Combined: length (bits 0-61), flags (bits 62-63) */
            /* bit 63: has_escapes - True if string contains escape sequences */
            /* bit 62: is_decoded - True if decoded pointer is set */
            /* bits 61-0: actual length (supports up to 2 PB strings) */
            char* decoded; /* Lazy-decoded string (NULL until needed) */
            size_t decoded_length;
        } string;
        edn_name_t symbol;
        edn_name_t keyword;
        struct {
            edn_value_t** elements;
            size_t count;
        } list;
        struct {
            edn_value_t** elements;
            size_t count;
        } vector;
        struct {
            edn_value_t** keys;
            edn_value_t** values;
            size_t count;
            edn_collection_index_t* index;
        } map;
        struct {
            edn_value_t** elements;
            size_t count;
            edn_collection_index_t* index;
        } set;
        struct {
            const char* tag;
            size_t tag_length;
            edn_value_t* value;
        } tagged;
        struct {
            void* data;
            uint32_t type_id;
        } external;
    } as;
    edn_arena_t* arena; /* Arena that owns this value */
};

/* String packing flags and helper functions */
#define EDN_STRING_FLAG_HAS_ESCAPES (1ULL << 63)
#define EDN_STRING_FLAG_IS_DECODED (1ULL << 62)
#define EDN_STRING_LENGTH_MASK ((1ULL << 62) - 1)

static inline size_t edn_string_get_length(const edn_value_t* value) {
    return value->as.string.length_and_flags & EDN_STRING_LENGTH_MASK;
}

static inline bool edn_string_has_escapes(const edn_value_t* value) {
    return (value->as.string.length_and_flags & EDN_STRING_FLAG_HAS_ESCAPES) != 0;
}

static inline bool edn_string_is_text_block(const edn_value_t* value) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* A block stores its decoded text in place of the original spelling. */
    return value->as.string.data == value->as.string.decoded;
#else
    (void) value;
    return false;
#endif
}

static inline bool edn_string_needs_escape(char c) {
    return c == '"' || c == '\\';
}

static inline void edn_string_set_length(edn_value_t* value, size_t length) {
    value->as.string.length_and_flags =
        (value->as.string.length_and_flags & ~EDN_STRING_LENGTH_MASK) | length;
}

static inline void edn_string_set_has_escapes(edn_value_t* value, bool has_escapes) {
    if (has_escapes) {
        value->as.string.length_and_flags |= EDN_STRING_FLAG_HAS_ESCAPES;
    } else {
        value->as.string.length_and_flags &= ~EDN_STRING_FLAG_HAS_ESCAPES;
    }
}

enum { EDN_COLLECTION_PAGE_SIZE = 256 };

typedef struct edn_collection_page {
    struct edn_collection_page* prev;
    struct edn_collection_page* next;
    size_t used;
    edn_value_t* items[EDN_COLLECTION_PAGE_SIZE];
} edn_collection_page_t;

/* Parser state */
typedef struct {
    const char* input;
    const char* current;
    const char* end;
    size_t depth;     /* Current nesting depth for collections */
    size_t max_depth; /* Maximum allowed depth */
    edn_arena_t* arena;
    edn_error_t error;
    const char* error_message;
    const char* error_start; /* Start of error range (byte offset into input) */
    const char* error_end;   /* End of error range (byte offset into input) */
    /* Reader configuration (optional) */
    edn_reader_registry_t* reader_registry;
    edn_default_reader_mode_t default_reader_mode;
    /* Discard mode - when true, readers are not invoked */
    bool discard_mode;
    edn_collection_page_t* page;
} edn_parser_t;

static inline edn_parser_t edn_parser_init(const char* input, size_t length, edn_arena_t* arena,
                                           edn_collection_page_t* page) {
    if (page) {
        page->prev = NULL;
        page->next = NULL;
        page->used = 0;
    }
    return (edn_parser_t) {.input = input,
                           .current = input,
                           .end = input + length,
                           .arena = arena,
                           .max_depth = EDN_DEFAULT_MAX_DEPTH,
                           .default_reader_mode = EDN_DEFAULT_READER_PASSTHROUGH,
                           .page = page};
}

/**
 * Set parser error state in one call.
 *
 * Standard convention for all error sites in the parser:
 * - `code`: an EDN_ERROR_* enum value
 * - `message`: human-readable description; should be a single sentence, no
 *   trailing period, starting with a capital letter, naming the offending
 *   construct (e.g. "Unterminated list", "Invalid hex digit in character
 *   escape"). Quote literal delimiters with single quotes ('}', ')').
 * - `start`/`end`: byte pointers into `parser->input`. `start` points at the
 *   first byte of the offending range; `end` points one past the last byte
 *   (half-open). For zero-width errors at a position, pass `end == start` or
 *   `end == parser->current`.
 */
static inline void edn_parser_set_error(edn_parser_t* parser, edn_error_t code, const char* message,
                                        const char* start, const char* end) {
    parser->error = code;
    parser->error_message = message;
    parser->error_start = start;
    parser->error_end = end;
}

static inline const char* edn_depth_error(size_t depth, size_t max_depth) {
    return depth >= max_depth ? "Maximum nesting depth exceeded" : NULL;
}

/**
 * Enter one nesting level. Returns false if the depth cap would be exceeded.
 * On failure, sets parser->error to EDN_ERROR_MAX_DEPTH_EXCEEDED.
 *
 * Every recursive descent in the parser (collections, tagged, metadata,
 * discard, namespaced map) MUST gate on this before recursing.
 */
static inline bool edn_enter_depth(edn_parser_t* parser) {
    const char* error = edn_depth_error(parser->depth, parser->max_depth);
    if (error) {
        edn_parser_set_error(parser, EDN_ERROR_MAX_DEPTH_EXCEEDED, error, parser->current,
                             parser->current);
        return false;
    }
    parser->depth++;
    return true;
}

static inline void edn_leave_depth(edn_parser_t* parser) {
    if (parser->depth > 0) {
        parser->depth--;
    }
}

edn_arena_t* edn_arena_create(void);
edn_arena_t* edn_arena_from_file(FILE* stream, const char** input, size_t* length);
void edn_arena_destroy(edn_arena_t* arena);
void* edn_arena_alloc(edn_arena_t* arena, size_t size);

static inline edn_value_t* edn_arena_alloc_value_with_items(edn_arena_t* arena, size_t count,
                                                            size_t width) {
    if (count > (SIZE_MAX - sizeof(edn_value_t)) / sizeof(edn_value_t*) / width) {
        return NULL;
    }
    size_t size = sizeof(edn_value_t) + count * width * sizeof(edn_value_t*);
    edn_value_t* value = edn_arena_alloc(arena, size);
    if (value) {
        value->cached_hash = 0;
        value->as.map.index = NULL;
        value->as.set.index = NULL;
        value->source_start = 0;
        value->source_end = 0;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        value->metadata = NULL;
#endif
    }
    return value;
}

static inline edn_value_t* edn_arena_alloc_value(edn_arena_t* arena) {
    return edn_arena_alloc_value_with_items(arena, 0, 1);
}

/**
 * Delimiter lookup table for fast character classification.
 * 
 * Single memory lookup replaces multiple branches.
 * Cache-friendly: entire table fits in L1 cache (256 bytes).
 * 
 * Used by both identifier and character parsing.
 * 
 * 2 = not a delimiter, but invalid in identifiers (stops identifier scanning)
 * 1 = delimiter (stops scanning)
 * 0 = valid character in identifiers
 */
static const uint8_t DELIMITER_TABLE[256] = {
/* 0x00-0x1F: Control characters */
/* Following Clojure behavior: */
/* - Whitespace delimiters: 0x09-0x0D (tab, LF, VT, FF, CR) and 0x1C-0x1F (FS, GS, RS, US) */
/* - Valid in identifiers: 0x01-0x08, 0x0E-0x1B (and DEL, 0x7F) */
/* - NUL (0x00) is valid in identifiers only with the Clojure extension. */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    0, /* 0x00: NUL - valid in identifiers */
#else
    2, /* 0x00: NUL - invalid in identifiers */
#endif
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1,

    /* 0x20-0x2F */
    1, /* 0x20: space - delimiter */
    0, /* 0x21: ! - valid */
    1, /* 0x22: " - delimiter (string) */
    0, /* 0x23: # - valid (dispatch only as first character) */
    0, /* 0x24: $ - valid */
    0, /* 0x25: % - valid */
    0, /* 0x26: & - valid */
    0, /* 0x27: ' - valid */
    1, /* 0x28: ( - delimiter (list) */
    1, /* 0x29: ) - delimiter (list) */
    0, /* 0x2A: * - valid */
    0, /* 0x2B: + - valid */
    1, /* 0x2C: , - delimiter (whitespace) */
    0, /* 0x2D: - - valid */
    0, /* 0x2E: . - valid */
    0, /* 0x2F: / - valid (namespace separator) */

    /* 0x30-0x3F: Digits and punctuation */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* 0-9: valid */
    0,                            /* 0x3A: : - valid (keyword prefix) */
    1,                            /* 0x3B: ; - delimiter (comment) */
    0,                            /* 0x3C: < - valid */
    0,                            /* 0x3D: = - valid */
    0,                            /* 0x3E: > - valid */
    0,                            /* 0x3F: ? - valid */

    /* 0x40-0x5F: Uppercase letters and symbols */
    2,                                              /* 0x40: @ - invalid in identifiers */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* A-P */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                   /* Q-Z */
    1,                                              /* 0x5B: [ - delimiter (vector) */
    1,                                              /* 0x5C: \ - delimiter (character) */
    1,                                              /* 0x5D: ] - delimiter (vector) */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    1, /* 0x5E: ^ - metadata prefix */
#else
    2, /* 0x5E: ^ - invalid in identifiers */
#endif
    0, /* 0x5F: _ - valid */

    /* 0x60-0x7F: Lowercase letters and symbols */
    2,                                              /* 0x60: ` - invalid in identifiers */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, /* a-p */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                   /* q-z */
    1,                                              /* 0x7B: { - delimiter (map) */
    0,                                              /* 0x7C: | - valid */
    1,                                              /* 0x7D: } - delimiter (map) */
    2,                                              /* 0x7E: ~ - invalid in identifiers */
    0,                                              /* 0x7F: DEL - valid (as in Clojure) */

    /* 0x80-0xFF: Extended ASCII / UTF-8 continuation bytes (all valid) */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

/**
 * Fast delimiter check using lookup table.
 * 
 * Single memory access, no branches.
 * Inlined for zero-cost abstraction.
 * 
 * Used by number and character parsing.
 */
static inline bool is_delimiter(unsigned char c) {
    return DELIMITER_TABLE[c] == 1;
}

/**
 * True where identifier scanning stops: at a delimiter, or at a character
 * that makes the identifier invalid. See is_invalid_constituent().
 */
static inline bool is_identifier_end(unsigned char c) {
    return DELIMITER_TABLE[c] != 0;
}

static inline bool is_invalid_constituent(unsigned char c) {
    return DELIMITER_TABLE[c] == 2;
}

/**
 * A tag starts with an alphabetic character. Any non-ASCII byte is accepted
 * as one, since identifiers are not decoded.
 */
static inline bool is_tag_start(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

typedef enum {
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_STRING,
    CHAR_TYPE_CHARACTER,
    CHAR_TYPE_LIST_OPEN,
    CHAR_TYPE_VECTOR_OPEN,
    CHAR_TYPE_MAP_OPEN,
    CHAR_TYPE_HASH,
    CHAR_TYPE_SIGN,
    CHAR_TYPE_DIGIT,
    CHAR_TYPE_DELIMITER,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    CHAR_TYPE_METADATA,
#endif
} char_dispatch_type_t;

static inline char_dispatch_type_t edn_char_type(unsigned char c) {
    /* Unlisted bytes default to CHAR_TYPE_IDENTIFIER. */
    static const uint8_t types[256] = {
        ['"'] = CHAR_TYPE_STRING,      ['\\'] = CHAR_TYPE_CHARACTER, ['('] = CHAR_TYPE_LIST_OPEN,
        ['['] = CHAR_TYPE_VECTOR_OPEN, ['{'] = CHAR_TYPE_MAP_OPEN,   [')'] = CHAR_TYPE_DELIMITER,
        [']'] = CHAR_TYPE_DELIMITER,   ['}'] = CHAR_TYPE_DELIMITER,  ['#'] = CHAR_TYPE_HASH,
        ['+'] = CHAR_TYPE_SIGN,        ['-'] = CHAR_TYPE_SIGN,       ['0'] = CHAR_TYPE_DIGIT,
        ['1'] = CHAR_TYPE_DIGIT,       ['2'] = CHAR_TYPE_DIGIT,      ['3'] = CHAR_TYPE_DIGIT,
        ['4'] = CHAR_TYPE_DIGIT,       ['5'] = CHAR_TYPE_DIGIT,      ['6'] = CHAR_TYPE_DIGIT,
        ['7'] = CHAR_TYPE_DIGIT,       ['8'] = CHAR_TYPE_DIGIT,      ['9'] = CHAR_TYPE_DIGIT,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        ['^'] = CHAR_TYPE_METADATA,
#endif
    };
    return (char_dispatch_type_t) types[c];
}

static inline bool edn_is_whitespace(unsigned char c) {
    return c == ',' || (c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x20);
}

typedef enum {
    EDN_HASH_TAG,
    EDN_HASH_DISCARD,
    EDN_HASH_SET,
    EDN_HASH_SYMBOLIC,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    EDN_HASH_NAMESPACE,
#endif
} edn_hash_kind_t;

static inline edn_hash_kind_t edn_hash_dispatch(unsigned char c) {
    switch (c) {
        case '_':
            return EDN_HASH_DISCARD;
        case '{':
            return EDN_HASH_SET;
        case '#':
            return EDN_HASH_SYMBOLIC;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case ':':
            return EDN_HASH_NAMESPACE;
#endif
        default:
            return EDN_HASH_TAG;
    }
}

static inline const char* edn_tag_start_error(unsigned char c, size_t* length) {
    if (is_tag_start(c))
        return NULL;
    if (edn_is_whitespace(c)) {
        *length = 1;
        return "Tagged literal tag must immediately follow '#' (no whitespace allowed)";
    }
    *length = 2;
    return "Tag must be a symbol starting with an alphabetic character";
}

static inline void edn_advance_position(edn_error_position_t* pos, const char* begin,
                                        const char* end) {
    const char* line = begin;
    while (line < end) {
        const char* lf = memchr(line, '\n', (size_t) (end - line));
        if (!lf)
            break;
        line = lf;
        do {
            pos->line++;
            line++;
        } while (line < end && *line == '\n');
        pos->column = 1;
    }
    pos->offset += (size_t) (end - begin);
    pos->column += (size_t) (end - line);
}

void edn_parser_error_positions(const edn_parser_t* parser, edn_error_position_t base,
                                edn_result_t* result);

bool edn_skip_whitespace(edn_parser_t* parser);
edn_value_t* edn_read_value(edn_parser_t* parser);

const char* edn_simd_skip_whitespace(const char* ptr, const char* end);
const char* edn_simd_find_quote(const char* ptr, const char* end, bool* out_has_backslash);

/* String parsing functions */
char* edn_decode_string(edn_arena_t* arena, const char* data, size_t length);
char* edn_decode_string_with_length(edn_arena_t* arena, const char* data, size_t length,
                                    size_t* decoded_length);
edn_value_t* edn_read_string(edn_parser_t* parser);
edn_value_t* edn_finish_string(edn_parser_t* parser, const char* closing_quote, bool has_escapes);

/* Number parsing functions */
typedef enum {
    EDN_NUMBER_INT64,  /* Fits in int64_t */
    EDN_NUMBER_BIGINT, /* Overflow, needs BigInt */
    EDN_NUMBER_DOUBLE, /* Has decimal point or exponent */
    EDN_NUMBER_BIGDEC, /* BigDecimal - exact precision with M suffix */
    EDN_NUMBER_INVALID /* Parse error */
} edn_number_type_t;

typedef struct {
    const char* start;        /* Start of entire number (includes sign) */
    const char* end;          /* End of entire number (includes N suffix if present) */
    const char* digits_start; /* Start of actual digits (after sign and radix prefix) */
    const char* digits_end;   /* End of digits (excludes N suffix, for BigInt storage) */
    edn_number_type_t type;   /* Detected type */
    uint8_t radix;            /* Number base (2-36, default 10) */
    bool negative;            /* Sign */
    bool valid;               /* True if valid number */
} edn_number_scan_t;

edn_value_t* edn_read_number(edn_parser_t* parser);
bool edn_parse_double(const char* start, const char* end, double* out);

/* SIMD number helper */
const char* edn_simd_scan_digits(const char* ptr, const char* end);

size_t edn_decode_utf8_char(const char* ptr, const char* end, uint32_t* codepoint);
edn_value_t* edn_read_character(edn_parser_t* parser);

/* Identifier parsing functions */
typedef struct {
    const char* end;          /* Pointer to first delimiter (end of identifier) */
    const char* first_slash;  /* Pointer to first '/', or NULL if none found */
    bool has_adjacent_colons; /* True if '::' was found (invalid identifier) */
} edn_identifier_scan_result_t;

edn_identifier_scan_result_t edn_simd_scan_identifier(const char* ptr, const char* end);
edn_value_t* edn_read_identifier(edn_parser_t* parser);
bool edn_valid_identifier(const edn_name_t* id, bool keyword);
bool edn_valid_tag(const char* tag, size_t length);

/* Symbolic value parsing function */
edn_value_t* edn_read_symbolic_value(edn_parser_t* parser);

static inline char_dispatch_type_t edn_atom_type(char_dispatch_type_t kind, const char* start,
                                                 size_t length) {
    if (kind != CHAR_TYPE_SIGN)
        return kind;
    return length >= 2 && start[1] >= '0' && start[1] <= '9' ? CHAR_TYPE_DIGIT
                                                             : CHAR_TYPE_IDENTIFIER;
}

/* Hash dispatch must have resolved '#' to a symbolic value. */
static inline edn_value_t* edn_read_atom(edn_parser_t* parser, char_dispatch_type_t kind) {
    switch (edn_atom_type(kind, parser->current, parser->end - parser->current)) {
        case CHAR_TYPE_CHARACTER:
            return edn_read_character(parser);
        case CHAR_TYPE_HASH:
            return edn_read_symbolic_value(parser);
        case CHAR_TYPE_DIGIT:
            return edn_read_number(parser);
        default:
            return edn_read_identifier(parser);
    }
}

/* Value equality and comparison functions */
bool edn_value_equal(const edn_value_t* a, const edn_value_t* b);
int edn_value_compare(const void* a, const void* b);
uint64_t edn_value_hash(const edn_value_t* value);

static inline uint32_t edn_index_hash(const edn_value_t* value) {
    if (!value->cached_hash) {
        edn_value_hash(value);
    }
    return value->cached_hash;
}

size_t edn_collection_find(const edn_value_t* collection, const edn_value_t* key);

/* Uniqueness checking (for sets and maps) */
bool edn_has_duplicates(edn_value_t** elements, size_t count);
bool edn_collection_has_duplicates(edn_value_t* collection);
bool edn_value_can_index(const edn_value_t* value, bool retained);
edn_collection_index_t* edn_build_index(edn_arena_t* arena, edn_value_t* const* keys, size_t count,
                                        bool* duplicate);

const char* edn_unmatched_delimiter(char c);
const char* edn_unterminated_collection(edn_type_t type, bool namespaced);
const char* edn_mismatched_delimiter(edn_type_t type, bool namespaced);

/* Collection parsers */
edn_value_t* edn_read_list(edn_parser_t* parser);
edn_value_t* edn_read_vector(edn_parser_t* parser);
edn_value_t* edn_read_set(edn_parser_t* parser);
edn_value_t* edn_read_map(edn_parser_t* parser);

/* Tagged literal parser */
edn_value_t* edn_read_tagged(edn_parser_t* parser);

/* Discard reader macro parser */
edn_value_t* edn_read_discarded_value(edn_parser_t* parser);

/* Internal reader lookup (for non-null-terminated tag strings) */
edn_reader_fn edn_reader_lookup_internal(const edn_reader_registry_t* registry, const char* tag,
                                         size_t tag_length);

/* External type equality/hash lookup (for use by equality.c) */
edn_external_equal_fn edn_external_lookup_equal(uint32_t type_id);
edn_external_hash_fn edn_external_lookup_hash(uint32_t type_id);

/* Namespaced map parser (Clojure extension, requires EDN_ENABLE_CLOJURE_EXTENSION) */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
edn_value_t* edn_read_namespaced_map(edn_parser_t* parser);
#endif

/* Metadata parser (Clojure extension, requires EDN_ENABLE_CLOJURE_EXTENSION) */
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
edn_value_t* edn_read_metadata(edn_parser_t* parser);
#endif

/* Text block parser (experimental, requires EDN_ENABLE_EXPERIMENTAL_EXTENSION) */
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
edn_value_t* edn_parse_text_block(edn_parser_t* parser);
#endif

#endif /* EDN_INTERNAL_H */
