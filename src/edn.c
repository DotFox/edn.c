#include "../include/edn.h"

#include <stdlib.h>
#include <string.h>

#include "edn_internal.h"

/* Optional mutex for thread-safe access to the process-global external-type registry.
 * On POSIX we use pthread; on Windows we use a SRWLOCK. If neither is available the
 * registry remains unsynchronized (callers must serialize externally). */
#if defined(_WIN32)
#include <windows.h>
static SRWLOCK g_external_registry_lock = SRWLOCK_INIT;
#define EDN_EXT_LOCK_WRITE() AcquireSRWLockExclusive(&g_external_registry_lock)
#define EDN_EXT_UNLOCK_WRITE() ReleaseSRWLockExclusive(&g_external_registry_lock)
#define EDN_EXT_LOCK_READ() AcquireSRWLockShared(&g_external_registry_lock)
#define EDN_EXT_UNLOCK_READ() ReleaseSRWLockShared(&g_external_registry_lock)
#elif defined(__unix__) || defined(__APPLE__)
#include <pthread.h>
static pthread_mutex_t g_external_registry_lock = PTHREAD_MUTEX_INITIALIZER;
#define EDN_EXT_LOCK_WRITE() pthread_mutex_lock(&g_external_registry_lock)
#define EDN_EXT_UNLOCK_WRITE() pthread_mutex_unlock(&g_external_registry_lock)
#define EDN_EXT_LOCK_READ() pthread_mutex_lock(&g_external_registry_lock)
#define EDN_EXT_UNLOCK_READ() pthread_mutex_unlock(&g_external_registry_lock)
#else
#define EDN_EXT_LOCK_WRITE() ((void) 0)
#define EDN_EXT_UNLOCK_WRITE() ((void) 0)
#define EDN_EXT_LOCK_READ() ((void) 0)
#define EDN_EXT_UNLOCK_READ() ((void) 0)
#endif

static edn_value_t* edn_read_value_internal(edn_parser_t* parser, bool* reached_eof);

static edn_error_position_t edn_error_position(const char* input, size_t length, size_t offset,
                                               edn_error_position_t previous) {
    size_t line = previous.line;
    size_t line_start = previous.offset - (previous.column - 1);
    size_t pos = previous.offset;
    size_t limit = offset < length ? offset : length;
    while (pos < limit) {
        const char* newline = memchr(input + pos, '\n', limit - pos);
        if (newline == NULL) {
            break;
        }
        pos = (size_t) (newline - input);
        do {
            line++;
            pos++;
        } while (pos < limit && input[pos] == '\n');
        line_start = pos;
    }
    return (edn_error_position_t) {offset, line, offset - line_start + 1};
}

static void edn_set_unmatched_delimiter_error(edn_parser_t* parser) {
    char c = parser->current < parser->end ? *parser->current : '\0';
    const char* msg;
    if (c == ')') {
        msg = "Unmatched closing delimiter ')'";
    } else if (c == ']') {
        msg = "Unmatched closing delimiter ']'";
    } else {
        msg = "Unmatched closing delimiter '}'";
    }
    edn_parser_set_error(parser, EDN_ERROR_UNMATCHED_DELIMITER, msg, parser->current,
                         parser->current + 1);
}

static inline bool edn_seek_value(edn_parser_t* parser) {
    while (parser->current < parser->end) {
        unsigned char c = (unsigned char) *parser->current;
        if (c == ',' || c == ';' || (c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x20)) {
            if (!edn_skip_whitespace(parser)) {
                return false;
            }
        }

        const char* p = parser->current;
        if (*p != '#' || p + 1 == parser->end || p[1] != '_') {
            return true;
        }

        if (!edn_enter_depth(parser)) {
            return false;
        }
        edn_read_discarded_value(parser);
        edn_leave_depth(parser);
        if (parser->error != EDN_OK) {
            return false;
        }
    }
    return false;
}

static edn_result_t edn_parse(const char* input, size_t length, const edn_parse_options_t* options,
                              bool document, edn_arena_t* arena) {
    edn_result_t result = {0};

    if (!input) {
        result.error = EDN_ERROR_INVALID_SYNTAX;
        result.error_message = "Input is NULL";
        return result;
    }

    if (length == 0) {
        length = strlen(input);
    }

    edn_parser_t parser;
    parser.input = input;
    parser.current = input;
    parser.end = input + length;
    parser.depth = 0;
    parser.max_depth = EDN_DEFAULT_MAX_DEPTH;
    parser.arena = arena ? arena : edn_arena_create();
    if (!parser.arena) {
        result.error = EDN_ERROR_OUT_OF_MEMORY;
        result.error_message = "Out of memory allocating parser arena";
        return result;
    }
    parser.error = EDN_OK;
    parser.error_message = NULL;
    parser.error_start = NULL;
    parser.error_end = NULL;

    /* Defaults */
    parser.reader_registry = NULL;
    parser.default_reader_mode = EDN_DEFAULT_READER_PASSTHROUGH;

    /* Honor caller-provided fields. struct_size lets us add fields later
     * without breaking older callers: we only read fields the caller's struct
     * is large enough to contain. A struct_size of 0 is treated as the full
     * current size (zero-init via `{0}` is the canonical idiom). */
    if (options != NULL) {
        size_t sz = options->struct_size == 0 ? sizeof(edn_parse_options_t) : options->struct_size;
        if (sz >=
            offsetof(edn_parse_options_t, reader_registry) + sizeof(options->reader_registry)) {
            parser.reader_registry = options->reader_registry;
        }
        if (sz >= offsetof(edn_parse_options_t, default_reader_mode) +
                      sizeof(options->default_reader_mode)) {
            parser.default_reader_mode = options->default_reader_mode;
        }
        if (sz >= offsetof(edn_parse_options_t, max_depth) + sizeof(options->max_depth) &&
            options->max_depth > 0) {
            parser.max_depth = options->max_depth;
        }
    }

    parser.discard_mode = false;
    edn_collection_stack_init(&parser);

    bool reached_eof = false;
    result.value = edn_read_value_internal(&parser, &reached_eof);

    if (result.value == NULL && parser.error == EDN_OK) {
        edn_set_unmatched_delimiter_error(&parser);
    }

    if (document && parser.error == EDN_OK && edn_seek_value(&parser)) {
        const char* p = parser.current;
        if (*p == ')' || *p == ']' || *p == '}') {
            edn_set_unmatched_delimiter_error(&parser);
        } else {
            edn_parser_set_error(&parser, EDN_ERROR_INVALID_SYNTAX,
                                 "Unexpected input after document", p, p + 1);
        }
    }

    result.error = parser.error;
    result.error_message = parser.error_message;

    if (result.error != EDN_OK) {
        result.value = NULL;
        const char* start_ptr = parser.error_start ? parser.error_start : parser.current;
        const char* end_ptr = parser.error_end ? parser.error_end : parser.current;
        size_t start_offset = (size_t) (start_ptr - input);
        size_t end_offset = (size_t) (end_ptr - input);
        edn_error_position_t initial = {0, 1, 1};
        result.error_start = edn_error_position(input, length, start_offset, initial);
        result.error_end = edn_error_position(
            input, length, end_offset, end_offset >= start_offset ? result.error_start : initial);
    }

    /* Handle EOF error with eof_value option */
    size_t opts_size = (options == NULL) ? 0
                                         : (options->struct_size == 0 ? sizeof(edn_parse_options_t)
                                                                      : options->struct_size);
    bool eof_value_available =
        options != NULL &&
        opts_size >= offsetof(edn_parse_options_t, eof_value) + sizeof(options->eof_value) &&
        options->eof_value != NULL;
    if (!document && result.error == EDN_ERROR_UNEXPECTED_EOF && reached_eof &&
        eof_value_available) {
        if (!arena) {
            edn_arena_destroy(parser.arena);
        }
        result.value = options->eof_value;
        result.error = EDN_OK;
        result.error_message = NULL;
    } else if (!arena && (!result.value || !result.value->arena)) {
        edn_arena_destroy(parser.arena);
    }

    return result;
}

edn_result_t edn_read(const char* input, size_t length) {
    return edn_parse(input, length, NULL, false, NULL);
}

edn_result_t edn_read_document(const char* input, size_t length) {
    return edn_parse(input, length, NULL, true, NULL);
}

edn_result_t edn_read_with_options(const char* input, size_t length,
                                   const edn_parse_options_t* options) {
    return edn_parse(input, length, options, false, NULL);
}

static edn_result_t file_error(edn_error_t code, const char* message) {
    edn_result_t result = {0};
    result.error = code;
    result.error_message = message;
    return result;
}

edn_result_t edn_read_file(FILE* stream, const edn_parse_options_t* options) {
    if (!stream) {
        return file_error(EDN_ERROR_INVALID_ARGUMENT, "Input stream is NULL");
    }

    const char* input;
    size_t length;
    edn_arena_t* arena = edn_arena_from_file(stream, &input, &length);
    if (!arena) {
        if (ferror(stream)) {
            return file_error(EDN_ERROR_IO_FAILURE, "Could not read input stream");
        }
        return file_error(EDN_ERROR_OUT_OF_MEMORY, "Out of memory reading input stream");
    }

    edn_result_t result = edn_parse(input, length, options, true, arena);
    if (!result.value) {
        edn_arena_destroy(arena);
    }
    return result;
}

edn_result_t edn_read_path(const char* path, const edn_parse_options_t* options) {
    if (!path) {
        return file_error(EDN_ERROR_INVALID_ARGUMENT, "Input path is NULL");
    }
    FILE* stream = fopen(path, "rb");
    if (!stream) {
        return file_error(EDN_ERROR_IO_FAILURE, "Could not open input file");
    }
    edn_result_t result = edn_read_file(stream, options);
    if (fclose(stream) != 0 && result.error == EDN_OK) {
        edn_free(result.value);
        return file_error(EDN_ERROR_IO_FAILURE, "Could not close input file");
    }
    return result;
}

static edn_result_t context_parse(edn_context_t* context, const char* input, size_t length,
                                  const edn_parse_options_t* options, bool document) {
    if (!context || context->reading) {
        edn_result_t error = {0};
        error.error = context ? EDN_ERROR_INVALID_STATE : EDN_ERROR_INVALID_ARGUMENT;
        error.error_message = context ? "Context is already reading" : "Context is NULL";
        return error;
    }
    edn_context_reset(context);
    context->reading = true;
    edn_result_t result = edn_parse(input, length, options, document, context->arena);
    context->reading = false;
    return result;
}

edn_result_t edn_context_read(edn_context_t* context, const char* input, size_t length,
                              const edn_parse_options_t* options) {
    return context_parse(context, input, length, options, false);
}

edn_result_t edn_context_read_document(edn_context_t* context, const char* input, size_t length,
                                       const edn_parse_options_t* options) {
    return context_parse(context, input, length, options, true);
}

void edn_free(edn_value_t* value) {
    if (!value || !value->arena || value->arena->retention_limit) {
        return;
    }
    edn_arena_destroy(value->arena);
}

edn_type_t edn_type(const edn_value_t* value) {
    return value ? value->type : EDN_TYPE_NIL;
}

bool edn_source_position(const edn_value_t* value, size_t* start, size_t* end) {
    if (!value) {
        return false;
    }
    if (start)
        *start = value->source_start;
    if (end)
        *end = value->source_end;
    return true;
}

bool edn_skip_whitespace(edn_parser_t* parser) {
    parser->current = edn_simd_skip_whitespace(parser->current, parser->end);
    return parser->current < parser->end;
}

static inline bool is_digit(char c) {
    return c >= '0' && c <= '9';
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

static const char_dispatch_type_t char_dispatch_table[256] = {
    /* 0x00-0x1F: Control characters → identifier (will fail parsing) */
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,
    CHAR_TYPE_IDENTIFIER,

    /* 0x20-0x2F: Space and punctuation */
    [' '] = CHAR_TYPE_IDENTIFIER,
    ['!'] = CHAR_TYPE_IDENTIFIER,
    ['"'] = CHAR_TYPE_STRING,
    ['#'] = CHAR_TYPE_HASH,
    ['$'] = CHAR_TYPE_IDENTIFIER,
    ['%'] = CHAR_TYPE_IDENTIFIER,
    ['&'] = CHAR_TYPE_IDENTIFIER,
    ['\''] = CHAR_TYPE_IDENTIFIER,
    ['('] = CHAR_TYPE_LIST_OPEN,
    [')'] = CHAR_TYPE_DELIMITER,
    ['*'] = CHAR_TYPE_IDENTIFIER,
    ['+'] = CHAR_TYPE_SIGN,
    [','] = CHAR_TYPE_IDENTIFIER,
    ['-'] = CHAR_TYPE_SIGN,
    ['.'] = CHAR_TYPE_IDENTIFIER,
    ['/'] = CHAR_TYPE_IDENTIFIER,

    /* 0x30-0x39: Digits */
    ['0'] = CHAR_TYPE_DIGIT,
    ['1'] = CHAR_TYPE_DIGIT,
    ['2'] = CHAR_TYPE_DIGIT,
    ['3'] = CHAR_TYPE_DIGIT,
    ['4'] = CHAR_TYPE_DIGIT,
    ['5'] = CHAR_TYPE_DIGIT,
    ['6'] = CHAR_TYPE_DIGIT,
    ['7'] = CHAR_TYPE_DIGIT,
    ['8'] = CHAR_TYPE_DIGIT,
    ['9'] = CHAR_TYPE_DIGIT,

    /* 0x3A-0x40: More punctuation */
    [':'] = CHAR_TYPE_IDENTIFIER,
    [';'] = CHAR_TYPE_IDENTIFIER,
    ['<'] = CHAR_TYPE_IDENTIFIER,
    ['='] = CHAR_TYPE_IDENTIFIER,
    ['>'] = CHAR_TYPE_IDENTIFIER,
    ['?'] = CHAR_TYPE_IDENTIFIER,
    ['@'] = CHAR_TYPE_IDENTIFIER,

    /* 0x41-0x5A: Uppercase letters */
    ['A'] = CHAR_TYPE_IDENTIFIER,
    ['B'] = CHAR_TYPE_IDENTIFIER,
    ['C'] = CHAR_TYPE_IDENTIFIER,
    ['D'] = CHAR_TYPE_IDENTIFIER,
    ['E'] = CHAR_TYPE_IDENTIFIER,
    ['F'] = CHAR_TYPE_IDENTIFIER,
    ['G'] = CHAR_TYPE_IDENTIFIER,
    ['H'] = CHAR_TYPE_IDENTIFIER,
    ['I'] = CHAR_TYPE_IDENTIFIER,
    ['J'] = CHAR_TYPE_IDENTIFIER,
    ['K'] = CHAR_TYPE_IDENTIFIER,
    ['L'] = CHAR_TYPE_IDENTIFIER,
    ['M'] = CHAR_TYPE_IDENTIFIER,
    ['N'] = CHAR_TYPE_IDENTIFIER,
    ['O'] = CHAR_TYPE_IDENTIFIER,
    ['P'] = CHAR_TYPE_IDENTIFIER,
    ['Q'] = CHAR_TYPE_IDENTIFIER,
    ['R'] = CHAR_TYPE_IDENTIFIER,
    ['S'] = CHAR_TYPE_IDENTIFIER,
    ['T'] = CHAR_TYPE_IDENTIFIER,
    ['U'] = CHAR_TYPE_IDENTIFIER,
    ['V'] = CHAR_TYPE_IDENTIFIER,
    ['W'] = CHAR_TYPE_IDENTIFIER,
    ['X'] = CHAR_TYPE_IDENTIFIER,
    ['Y'] = CHAR_TYPE_IDENTIFIER,
    ['Z'] = CHAR_TYPE_IDENTIFIER,

    /* 0x5B-0x60: Brackets and punctuation */
    ['['] = CHAR_TYPE_VECTOR_OPEN,
    ['\\'] = CHAR_TYPE_CHARACTER,
    [']'] = CHAR_TYPE_DELIMITER,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    ['^'] = CHAR_TYPE_METADATA,
#else
    ['^'] = CHAR_TYPE_IDENTIFIER,
#endif
    ['_'] = CHAR_TYPE_IDENTIFIER,
    ['`'] = CHAR_TYPE_IDENTIFIER,

    /* 0x61-0x7A: Lowercase letters */
    ['a'] = CHAR_TYPE_IDENTIFIER,
    ['b'] = CHAR_TYPE_IDENTIFIER,
    ['c'] = CHAR_TYPE_IDENTIFIER,
    ['d'] = CHAR_TYPE_IDENTIFIER,
    ['e'] = CHAR_TYPE_IDENTIFIER,
    ['f'] = CHAR_TYPE_IDENTIFIER,
    ['g'] = CHAR_TYPE_IDENTIFIER,
    ['h'] = CHAR_TYPE_IDENTIFIER,
    ['i'] = CHAR_TYPE_IDENTIFIER,
    ['j'] = CHAR_TYPE_IDENTIFIER,
    ['k'] = CHAR_TYPE_IDENTIFIER,
    ['l'] = CHAR_TYPE_IDENTIFIER,
    ['m'] = CHAR_TYPE_IDENTIFIER,
    ['n'] = CHAR_TYPE_IDENTIFIER,
    ['o'] = CHAR_TYPE_IDENTIFIER,
    ['p'] = CHAR_TYPE_IDENTIFIER,
    ['q'] = CHAR_TYPE_IDENTIFIER,
    ['r'] = CHAR_TYPE_IDENTIFIER,
    ['s'] = CHAR_TYPE_IDENTIFIER,
    ['t'] = CHAR_TYPE_IDENTIFIER,
    ['u'] = CHAR_TYPE_IDENTIFIER,
    ['v'] = CHAR_TYPE_IDENTIFIER,
    ['w'] = CHAR_TYPE_IDENTIFIER,
    ['x'] = CHAR_TYPE_IDENTIFIER,
    ['y'] = CHAR_TYPE_IDENTIFIER,
    ['z'] = CHAR_TYPE_IDENTIFIER,

    /* 0x7B-0x7F: More brackets and punctuation */
    ['{'] = CHAR_TYPE_MAP_OPEN,
    ['|'] = CHAR_TYPE_IDENTIFIER,
    ['}'] = CHAR_TYPE_DELIMITER,
    ['~'] = CHAR_TYPE_IDENTIFIER,
    [127] = CHAR_TYPE_IDENTIFIER,

    /* 0x80-0xFF: Extended ASCII → identifier */
    [128] = CHAR_TYPE_IDENTIFIER,
    [129] = CHAR_TYPE_IDENTIFIER,
    [130] = CHAR_TYPE_IDENTIFIER,
    [131] = CHAR_TYPE_IDENTIFIER,
    [132] = CHAR_TYPE_IDENTIFIER,
    [133] = CHAR_TYPE_IDENTIFIER,
    [134] = CHAR_TYPE_IDENTIFIER,
    [135] = CHAR_TYPE_IDENTIFIER,
    [136] = CHAR_TYPE_IDENTIFIER,
    [137] = CHAR_TYPE_IDENTIFIER,
    [138] = CHAR_TYPE_IDENTIFIER,
    [139] = CHAR_TYPE_IDENTIFIER,
    [140] = CHAR_TYPE_IDENTIFIER,
    [141] = CHAR_TYPE_IDENTIFIER,
    [142] = CHAR_TYPE_IDENTIFIER,
    [143] = CHAR_TYPE_IDENTIFIER,
    [144] = CHAR_TYPE_IDENTIFIER,
    [145] = CHAR_TYPE_IDENTIFIER,
    [146] = CHAR_TYPE_IDENTIFIER,
    [147] = CHAR_TYPE_IDENTIFIER,
    [148] = CHAR_TYPE_IDENTIFIER,
    [149] = CHAR_TYPE_IDENTIFIER,
    [150] = CHAR_TYPE_IDENTIFIER,
    [151] = CHAR_TYPE_IDENTIFIER,
    [152] = CHAR_TYPE_IDENTIFIER,
    [153] = CHAR_TYPE_IDENTIFIER,
    [154] = CHAR_TYPE_IDENTIFIER,
    [155] = CHAR_TYPE_IDENTIFIER,
    [156] = CHAR_TYPE_IDENTIFIER,
    [157] = CHAR_TYPE_IDENTIFIER,
    [158] = CHAR_TYPE_IDENTIFIER,
    [159] = CHAR_TYPE_IDENTIFIER,
    [160] = CHAR_TYPE_IDENTIFIER,
    [161] = CHAR_TYPE_IDENTIFIER,
    [162] = CHAR_TYPE_IDENTIFIER,
    [163] = CHAR_TYPE_IDENTIFIER,
    [164] = CHAR_TYPE_IDENTIFIER,
    [165] = CHAR_TYPE_IDENTIFIER,
    [166] = CHAR_TYPE_IDENTIFIER,
    [167] = CHAR_TYPE_IDENTIFIER,
    [168] = CHAR_TYPE_IDENTIFIER,
    [169] = CHAR_TYPE_IDENTIFIER,
    [170] = CHAR_TYPE_IDENTIFIER,
    [171] = CHAR_TYPE_IDENTIFIER,
    [172] = CHAR_TYPE_IDENTIFIER,
    [173] = CHAR_TYPE_IDENTIFIER,
    [174] = CHAR_TYPE_IDENTIFIER,
    [175] = CHAR_TYPE_IDENTIFIER,
    [176] = CHAR_TYPE_IDENTIFIER,
    [177] = CHAR_TYPE_IDENTIFIER,
    [178] = CHAR_TYPE_IDENTIFIER,
    [179] = CHAR_TYPE_IDENTIFIER,
    [180] = CHAR_TYPE_IDENTIFIER,
    [181] = CHAR_TYPE_IDENTIFIER,
    [182] = CHAR_TYPE_IDENTIFIER,
    [183] = CHAR_TYPE_IDENTIFIER,
    [184] = CHAR_TYPE_IDENTIFIER,
    [185] = CHAR_TYPE_IDENTIFIER,
    [186] = CHAR_TYPE_IDENTIFIER,
    [187] = CHAR_TYPE_IDENTIFIER,
    [188] = CHAR_TYPE_IDENTIFIER,
    [189] = CHAR_TYPE_IDENTIFIER,
    [190] = CHAR_TYPE_IDENTIFIER,
    [191] = CHAR_TYPE_IDENTIFIER,
    [192] = CHAR_TYPE_IDENTIFIER,
    [193] = CHAR_TYPE_IDENTIFIER,
    [194] = CHAR_TYPE_IDENTIFIER,
    [195] = CHAR_TYPE_IDENTIFIER,
    [196] = CHAR_TYPE_IDENTIFIER,
    [197] = CHAR_TYPE_IDENTIFIER,
    [198] = CHAR_TYPE_IDENTIFIER,
    [199] = CHAR_TYPE_IDENTIFIER,
    [200] = CHAR_TYPE_IDENTIFIER,
    [201] = CHAR_TYPE_IDENTIFIER,
    [202] = CHAR_TYPE_IDENTIFIER,
    [203] = CHAR_TYPE_IDENTIFIER,
    [204] = CHAR_TYPE_IDENTIFIER,
    [205] = CHAR_TYPE_IDENTIFIER,
    [206] = CHAR_TYPE_IDENTIFIER,
    [207] = CHAR_TYPE_IDENTIFIER,
    [208] = CHAR_TYPE_IDENTIFIER,
    [209] = CHAR_TYPE_IDENTIFIER,
    [210] = CHAR_TYPE_IDENTIFIER,
    [211] = CHAR_TYPE_IDENTIFIER,
    [212] = CHAR_TYPE_IDENTIFIER,
    [213] = CHAR_TYPE_IDENTIFIER,
    [214] = CHAR_TYPE_IDENTIFIER,
    [215] = CHAR_TYPE_IDENTIFIER,
    [216] = CHAR_TYPE_IDENTIFIER,
    [217] = CHAR_TYPE_IDENTIFIER,
    [218] = CHAR_TYPE_IDENTIFIER,
    [219] = CHAR_TYPE_IDENTIFIER,
    [220] = CHAR_TYPE_IDENTIFIER,
    [221] = CHAR_TYPE_IDENTIFIER,
    [222] = CHAR_TYPE_IDENTIFIER,
    [223] = CHAR_TYPE_IDENTIFIER,
    [224] = CHAR_TYPE_IDENTIFIER,
    [225] = CHAR_TYPE_IDENTIFIER,
    [226] = CHAR_TYPE_IDENTIFIER,
    [227] = CHAR_TYPE_IDENTIFIER,
    [228] = CHAR_TYPE_IDENTIFIER,
    [229] = CHAR_TYPE_IDENTIFIER,
    [230] = CHAR_TYPE_IDENTIFIER,
    [231] = CHAR_TYPE_IDENTIFIER,
    [232] = CHAR_TYPE_IDENTIFIER,
    [233] = CHAR_TYPE_IDENTIFIER,
    [234] = CHAR_TYPE_IDENTIFIER,
    [235] = CHAR_TYPE_IDENTIFIER,
    [236] = CHAR_TYPE_IDENTIFIER,
    [237] = CHAR_TYPE_IDENTIFIER,
    [238] = CHAR_TYPE_IDENTIFIER,
    [239] = CHAR_TYPE_IDENTIFIER,
    [240] = CHAR_TYPE_IDENTIFIER,
    [241] = CHAR_TYPE_IDENTIFIER,
    [242] = CHAR_TYPE_IDENTIFIER,
    [243] = CHAR_TYPE_IDENTIFIER,
    [244] = CHAR_TYPE_IDENTIFIER,
    [245] = CHAR_TYPE_IDENTIFIER,
    [246] = CHAR_TYPE_IDENTIFIER,
    [247] = CHAR_TYPE_IDENTIFIER,
    [248] = CHAR_TYPE_IDENTIFIER,
    [249] = CHAR_TYPE_IDENTIFIER,
    [250] = CHAR_TYPE_IDENTIFIER,
    [251] = CHAR_TYPE_IDENTIFIER,
    [252] = CHAR_TYPE_IDENTIFIER,
    [253] = CHAR_TYPE_IDENTIFIER,
    [254] = CHAR_TYPE_IDENTIFIER,
    [255] = CHAR_TYPE_IDENTIFIER,
};

edn_value_t* edn_read_value(edn_parser_t* parser) {
    return edn_read_value_internal(parser, NULL);
}

static edn_value_t* edn_read_value_internal(edn_parser_t* parser, bool* reached_eof) {
    if (!edn_seek_value(parser)) {
        if (parser->error == EDN_OK) {
            if (reached_eof != NULL) {
                *reached_eof = true;
            }
            edn_parser_set_error(parser, EDN_ERROR_UNEXPECTED_EOF, "Unexpected end of input",
                                 parser->current, parser->current);
        }
        return NULL;
    }

    unsigned char c = (unsigned char) *parser->current;
    char_dispatch_type_t dispatch_type = char_dispatch_table[c];

    switch (dispatch_type) {
        case CHAR_TYPE_STRING:
            return edn_read_string(parser);

        case CHAR_TYPE_CHARACTER:
            return edn_read_character(parser);

        case CHAR_TYPE_LIST_OPEN:
            return edn_read_list(parser);

        case CHAR_TYPE_VECTOR_OPEN:
            return edn_read_vector(parser);

        case CHAR_TYPE_MAP_OPEN:
            return edn_read_map(parser);

        case CHAR_TYPE_HASH:
            if (parser->current + 1 < parser->end) {
                char next = parser->current[1];
                if (next == '{') {
                    return edn_read_set(parser);
                } else if (next == '#') {
                    return edn_read_symbolic_value(parser);
                }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
                else if (next == ':') {
                    /* Namespaced map syntax: #:ns{...} */
                    return edn_read_namespaced_map(parser);
                }
#endif
            }
            return edn_read_tagged(parser);

        case CHAR_TYPE_SIGN:
            /* + or - requires lookahead to distinguish number from identifier */
            if (parser->current + 1 < parser->end && is_digit(parser->current[1])) {
                return edn_read_number(parser);
            }
            return edn_read_identifier(parser);

        case CHAR_TYPE_DIGIT:
            return edn_read_number(parser);

        case CHAR_TYPE_DELIMITER:
            /* Closing delimiters: ), ], } */
            if (parser->depth == 0) {
                /* Unmatched closing delimiter at top level */
                edn_set_unmatched_delimiter_error(parser);
                return NULL;
            }
            /* Inside collection - let collection parser handle it */
            return NULL;

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case CHAR_TYPE_METADATA:
            return edn_read_metadata(parser);
#endif

        case CHAR_TYPE_IDENTIFIER:
        default:
            /* Default: identifier (symbol, keyword, nil, true, false) */
            return edn_read_identifier(parser);
    }
}

const char* edn_string_get(const edn_value_t* value, size_t* length) {
    if (!value || value->type != EDN_TYPE_STRING) {
        if (length)
            *length = 0;
        return NULL;
    }

    /* Fast path: no escapes, return pointer directly (zero-copy) */
    if (!edn_string_has_escapes(value)) {
        size_t str_length = edn_string_get_length(value);
        if (length)
            *length = str_length;

        /* Need to add null terminator for zero-copy strings */
        /* For now, we'll need to allocate. In future, we can optimize this */
        if (!value->as.string.decoded) {
            /* Allocate and copy with null terminator */
            char* copy = edn_arena_alloc(value->arena, str_length + 1);
            if (copy) {
                memcpy(copy, value->as.string.data, str_length);
                copy[str_length] = '\0';
                /* Cast away const - we're modifying cached field */
                ((edn_value_t*) value)->as.string.decoded = copy;
                ((edn_value_t*) value)->as.string.decoded_length = str_length;
            }
        }
        return value->as.string.decoded;
    }

    /* Slow path: has escapes, decode if not already cached */
    if (!value->as.string.decoded) {
        size_t str_length = edn_string_get_length(value);
        size_t decoded_length;
        char* decoded = edn_decode_string_with_length(value->arena, value->as.string.data,
                                                      str_length, &decoded_length);
        if (!decoded) {
            if (length)
                *length = 0;
            return NULL;
        }
        /* Cast away const - we're modifying cached field */
        ((edn_value_t*) value)->as.string.decoded = decoded;
        ((edn_value_t*) value)->as.string.decoded_length = decoded_length;
    }

    if (length) {
        *length = value->as.string.decoded_length;
    }
    return value->as.string.decoded;
}

bool edn_int64_get(const edn_value_t* value, int64_t* out) {
    if (!value || !out || value->type != EDN_TYPE_INT) {
        return false;
    }
    *out = value->as.integer;
    return true;
}

bool edn_is_nil(const edn_value_t* value) {
    return value && value->type == EDN_TYPE_NIL;
}

bool edn_bool_get(const edn_value_t* value, bool* out) {
    if (!value || !out || value->type != EDN_TYPE_BOOL) {
        return false;
    }
    *out = value->as.boolean;
    return true;
}

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
/**
 * Clean underscores from BigInt/BigDecimal digit string.
 * Allocates and caches cleaned string in arena.
 */
static const char* clean_number_string(const char* digits, size_t length, edn_arena_t* arena,
                                       char** cleaned_cache) {
    /* Check if already cleaned */
    if (*cleaned_cache) {
        return *cleaned_cache;
    }

    /* Safety check */
    if (!digits || !arena) {
        return NULL;
    }

    /* Check if there are any underscores to clean */
    bool has_underscore = false;
    for (size_t i = 0; i < length; i++) {
        if (digits[i] == '_') {
            has_underscore = true;
            break;
        }
    }

    /* No underscores - can return original, but don't cache const pointer */
    if (!has_underscore) {
        return digits;
    }

    /* Allocate cleaned buffer */
    char* cleaned = (char*) edn_arena_alloc(arena, length + 1);
    if (!cleaned) {
        return NULL;
    }

    /* Copy without underscores */
    size_t j = 0;
    for (size_t i = 0; i < length; i++) {
        if (digits[i] != '_') {
            cleaned[j++] = digits[i];
        }
    }
    cleaned[j] = '\0';

    /* Cache the result */
    *cleaned_cache = cleaned;
    return cleaned;
}
#endif

const char* edn_bigint_get(const edn_value_t* value, size_t* length, bool* negative,
                           uint8_t* radix) {
    if (!value || value->type != EDN_TYPE_BIGINT) {
        if (length)
            *length = 0;
        if (negative)
            *negative = false;
        if (radix)
            *radix = 10;
        return NULL;
    }

    if (negative)
        *negative = value->as.bigint.negative;
    if (radix)
        *radix = value->as.bigint.radix;

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* Clean underscores lazily */
    if (!value->arena) {
        /* No arena - can't allocate cleaned string, return raw */
        if (length)
            *length = value->as.bigint.length;
        return value->as.bigint.digits;
    }

    const char* digits =
        clean_number_string(value->as.bigint.digits, value->as.bigint.length, value->arena,
                            &((edn_value_t*) value)->as.bigint.cleaned);
    if (!digits) {
        if (length)
            *length = 0;
        return NULL;
    }

    if (length) {
        /* If we returned a cleaned string (cached), it has null terminator */
        /* If we returned the original, we must use the stored length */
        if (((edn_value_t*) value)->as.bigint.cleaned != NULL) {
            *length = strlen(digits); /* Cleaned string - use strlen */
        } else {
            *length = value->as.bigint.length; /* Original string - use stored length */
        }
    }

    return digits;
#else
    if (length)
        *length = value->as.bigint.length;

    return value->as.bigint.digits;
#endif
}

bool edn_double_get(const edn_value_t* value, double* out) {
    if (!value || !out || value->type != EDN_TYPE_FLOAT) {
        return false;
    }
    *out = value->as.floating;
    return true;
}

const char* edn_bigdec_get(const edn_value_t* value, size_t* length, bool* negative) {
    if (!value || value->type != EDN_TYPE_BIGDEC) {
        if (length)
            *length = 0;
        if (negative)
            *negative = false;
        return NULL;
    }

    if (negative)
        *negative = value->as.bigdec.negative;

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* Clean underscores lazily */
    if (!value->arena) {
        /* No arena - can't allocate cleaned string, return raw */
        if (length)
            *length = value->as.bigdec.length;
        return value->as.bigdec.decimal;
    }

    const char* decimal =
        clean_number_string(value->as.bigdec.decimal, value->as.bigdec.length, value->arena,
                            &((edn_value_t*) value)->as.bigdec.cleaned);
    if (!decimal) {
        if (length)
            *length = 0;
        return NULL;
    }

    if (length) {
        /* If we returned a cleaned string (cached), it has null terminator */
        /* If we returned the original, we must use the stored length */
        if (((edn_value_t*) value)->as.bigdec.cleaned != NULL) {
            *length = strlen(decimal); /* Cleaned string - use strlen */
        } else {
            *length = value->as.bigdec.length; /* Original string - use stored length */
        }
    }

    return decimal;
#else
    if (length)
        *length = value->as.bigdec.length;

    return value->as.bigdec.decimal;
#endif
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
bool edn_ratio_get(const edn_value_t* value, int64_t* numerator, int64_t* denominator) {
    if (!value || value->type != EDN_TYPE_RATIO) {
        return false;
    }
    if (numerator)
        *numerator = value->as.ratio.numerator;
    if (denominator)
        *denominator = value->as.ratio.denominator;
    return true;
}

bool edn_bigratio_get(const edn_value_t* value, const char** numerator, size_t* numer_length,
                      bool* numer_negative, const char** denominator, size_t* denom_length) {
    if (!value || value->type != EDN_TYPE_BIGRATIO) {
        return false;
    }
    if (numerator)
        *numerator = value->as.bigratio.numerator;
    if (numer_length)
        *numer_length = value->as.bigratio.numer_length;
    if (numer_negative)
        *numer_negative = value->as.bigratio.numer_negative;
    if (denominator)
        *denominator = value->as.bigratio.denominator;
    if (denom_length)
        *denom_length = value->as.bigratio.denom_length;
    return true;
}
#endif

bool edn_number_as_double(const edn_value_t* value, double* out) {
    if (!value || !out) {
        return false;
    }

    switch (value->type) {
        case EDN_TYPE_INT:
            *out = (double) value->as.integer;
            return true;

        case EDN_TYPE_BIGINT:
            /* Convert BigInt string to double (may lose precision) */
            {
                /* Simple conversion - user should use proper BigInt library for precision */
                double result = 0.0;
                const char* ptr = value->as.bigint.digits;
                size_t len = value->as.bigint.length;
                uint8_t radix = value->as.bigint.radix;

                for (size_t i = 0; i < len; i++) {
                    int digit;
                    if (ptr[i] >= '0' && ptr[i] <= '9') {
                        digit = ptr[i] - '0';
                    } else if (ptr[i] >= 'a' && ptr[i] <= 'z') {
                        digit = 10 + (ptr[i] - 'a');
                    } else if (ptr[i] >= 'A' && ptr[i] <= 'Z') {
                        digit = 10 + (ptr[i] - 'A');
                    } else {
                        continue;
                    }
                    result = result * radix + digit;
                }

                *out = value->as.bigint.negative ? -result : result;
                return true;
            }

        case EDN_TYPE_FLOAT:
            *out = value->as.floating;
            return true;

        case EDN_TYPE_BIGDEC:
            /* Convert BigDecimal string to double (may lose precision) */
            {
                /* strtod() needs a NUL-terminated copy of the text, without the
                 * underscores the experimental extension allows. Text too long
                 * for the stack buffer is copied to the heap. */
                char stack_buffer[512];
                char* buffer = stack_buffer;
                const char* decimal = value->as.bigdec.decimal;
                size_t len = value->as.bigdec.length;

                if (len >= sizeof(stack_buffer)) {
                    buffer = malloc(len + 1);
                    if (!buffer) {
                        return false;
                    }
                }

                size_t buf_idx = 0;
                for (size_t i = 0; i < len; i++) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
                    if (decimal[i] == '_') {
                        continue;
                    }
#endif
                    buffer[buf_idx++] = decimal[i];
                }
                buffer[buf_idx] = '\0';

                double result = strtod(buffer, NULL);

                if (buffer != stack_buffer) {
                    free(buffer);
                }

                *out = value->as.bigdec.negative ? -result : result;
                return true;
            }

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_TYPE_RATIO:
            /* Convert ratio to double */
            if (value->as.ratio.denominator == 0) {
                return false;
            }
            *out = (double) value->as.ratio.numerator / (double) value->as.ratio.denominator;
            return true;
#endif

        default:
            return false;
    }
}

bool edn_character_get(const edn_value_t* value, uint32_t* out) {
    if (!value || !out || value->type != EDN_TYPE_CHARACTER) {
        return false;
    }
    *out = value->as.character;
    return true;
}

/* Type Predicates */

bool edn_is_string(const edn_value_t* value) {
    return value && value->type == EDN_TYPE_STRING;
}

bool edn_is_number(const edn_value_t* value) {
    if (!value) {
        return false;
    }
    switch (value->type) {
        case EDN_TYPE_INT:
        case EDN_TYPE_BIGINT:
        case EDN_TYPE_FLOAT:
        case EDN_TYPE_BIGDEC:
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_TYPE_RATIO:
#endif
            return true;
        default:
            return false;
    }
}

bool edn_is_integer(const edn_value_t* value) {
    return value && (value->type == EDN_TYPE_INT || value->type == EDN_TYPE_BIGINT);
}

bool edn_is_collection(const edn_value_t* value) {
    if (!value) {
        return false;
    }
    switch (value->type) {
        case EDN_TYPE_LIST:
        case EDN_TYPE_VECTOR:
        case EDN_TYPE_MAP:
        case EDN_TYPE_SET:
            return true;
        default:
            return false;
    }
}

/* String Utilities */

bool edn_string_equals(const edn_value_t* value, const char* str) {
    if (!value || !str || value->type != EDN_TYPE_STRING) {
        return false;
    }

    size_t len;
    const char* edn_str = edn_string_get(value, &len);
    if (!edn_str) {
        return false;
    }

    size_t str_len = strlen(str);
    if (len != str_len) {
        return false;
    }

    return memcmp(edn_str, str, len) == 0;
}

bool edn_symbol_get(const edn_value_t* value, const char** namespace, size_t* ns_length,
                    const char** name, size_t* name_length) {
    if (!value || !name || value->type != EDN_TYPE_SYMBOL) {
        return false;
    }

    if (namespace)
        *namespace = value->as.symbol.namespace;
    if (ns_length)
        *ns_length = value->as.symbol.ns_length;
    *name = value->as.symbol.name;
    if (name_length)
        *name_length = value->as.symbol.name_length;

    return true;
}

bool edn_keyword_get(const edn_value_t* value, const char** namespace, size_t* ns_length,
                     const char** name, size_t* name_length) {
    if (!value || !name || value->type != EDN_TYPE_KEYWORD) {
        return false;
    }

    if (namespace)
        *namespace = value->as.keyword.namespace;
    if (ns_length)
        *ns_length = value->as.keyword.ns_length;
    *name = value->as.keyword.name;
    if (name_length)
        *name_length = value->as.keyword.name_length;

    return true;
}

/* Collection API functions */

size_t edn_list_count(const edn_value_t* value) {
    if (!value || value->type != EDN_TYPE_LIST) {
        return 0;
    }
    return value->as.list.count;
}

edn_value_t* edn_list_get(const edn_value_t* value, size_t index) {
    if (!value || value->type != EDN_TYPE_LIST) {
        return NULL;
    }
    if (index >= value->as.list.count) {
        return NULL;
    }
    return value->as.list.elements[index];
}

size_t edn_vector_count(const edn_value_t* value) {
    if (!value || value->type != EDN_TYPE_VECTOR) {
        return 0;
    }
    return value->as.vector.count;
}

edn_value_t* edn_vector_get(const edn_value_t* value, size_t index) {
    if (!value || value->type != EDN_TYPE_VECTOR) {
        return NULL;
    }
    if (index >= value->as.vector.count) {
        return NULL;
    }
    return value->as.vector.elements[index];
}

size_t edn_set_count(const edn_value_t* value) {
    if (!value || value->type != EDN_TYPE_SET) {
        return 0;
    }
    return value->as.set.count;
}

edn_value_t* edn_set_get(const edn_value_t* value, size_t index) {
    if (!value || value->type != EDN_TYPE_SET) {
        return NULL;
    }
    if (index >= value->as.set.count) {
        return NULL;
    }
    return value->as.set.elements[index];
}

bool edn_set_contains(const edn_value_t* value, const edn_value_t* element) {
    if (!value || value->type != EDN_TYPE_SET || !element) {
        return false;
    }

    return edn_collection_find(value, element) != SIZE_MAX;
}

size_t edn_map_count(const edn_value_t* value) {
    if (!value || value->type != EDN_TYPE_MAP) {
        return 0;
    }
    return value->as.map.count;
}

edn_value_t* edn_map_get_key(const edn_value_t* value, size_t index) {
    if (!value || value->type != EDN_TYPE_MAP) {
        return NULL;
    }
    if (index >= value->as.map.count) {
        return NULL;
    }
    return value->as.map.keys[index];
}

edn_value_t* edn_map_get_value(const edn_value_t* value, size_t index) {
    if (!value || value->type != EDN_TYPE_MAP) {
        return NULL;
    }
    if (index >= value->as.map.count) {
        return NULL;
    }
    return value->as.map.values[index];
}

edn_value_t* edn_map_lookup(const edn_value_t* value, const edn_value_t* key) {
    if (!value || value->type != EDN_TYPE_MAP || !key) {
        return NULL;
    }

    size_t i = edn_collection_find(value, key);
    return i == SIZE_MAX ? NULL : value->as.map.values[i];
}

bool edn_map_contains_key(const edn_value_t* value, const edn_value_t* key) {
    if (!value || value->type != EDN_TYPE_MAP || !key) {
        return false;
    }

    return edn_collection_find(value, key) != SIZE_MAX;
}

/* Map Convenience Functions */

edn_value_t* edn_map_get_keyword(const edn_value_t* map, const char* keyword) {
    if (!map || !keyword || map->type != EDN_TYPE_MAP) {
        return NULL;
    }

    edn_value_t temp_key;
    temp_key.type = EDN_TYPE_KEYWORD;
    temp_key.as.keyword.namespace = NULL;
    temp_key.as.keyword.ns_length = 0;
    temp_key.as.keyword.name = keyword;
    temp_key.as.keyword.name_length = strlen(keyword);
    temp_key.arena = NULL;
    temp_key.cached_hash = 0;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    temp_key.metadata = NULL;
#endif

    return edn_map_lookup(map, &temp_key);
}

edn_value_t* edn_map_get_namespaced_keyword(const edn_value_t* map, const char* namespace,
                                            const char* name) {
    if (!map || !namespace || !name || map->type != EDN_TYPE_MAP) {
        return NULL;
    }

    edn_value_t temp_key;
    temp_key.type = EDN_TYPE_KEYWORD;
    temp_key.as.keyword.namespace = namespace;
    temp_key.as.keyword.ns_length = strlen(namespace);
    temp_key.as.keyword.name = name;
    temp_key.as.keyword.name_length = strlen(name);
    temp_key.arena = NULL;
    temp_key.cached_hash = 0;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    temp_key.metadata = NULL;
#endif

    return edn_map_lookup(map, &temp_key);
}

edn_value_t* edn_map_get_string_key(const edn_value_t* map, const char* key) {
    if (!map || !key || map->type != EDN_TYPE_MAP) {
        return NULL;
    }

    /* Compare against the decoded byte sequence of each string key, so a caller
     * supplying "a\nb" matches a parsed key written as "a\nb" (escape form). */
    size_t key_len = strlen(key);

    for (size_t i = 0; i < map->as.map.count; i++) {
        edn_value_t* candidate = map->as.map.keys[i];
        if (!candidate || candidate->type != EDN_TYPE_STRING) {
            continue;
        }
        size_t cand_len = 0;
        const char* cand_str = edn_string_get(candidate, &cand_len);
        if (!cand_str) {
            continue;
        }
        if (cand_len == key_len && memcmp(cand_str, key, key_len) == 0) {
            return map->as.map.values[i];
        }
    }
    return NULL;
}

bool edn_get_int(const edn_value_t* map, const char* keyword, int64_t* out) {
    return edn_int64_get(edn_map_get_keyword(map, keyword), out);
}

bool edn_get_bool(const edn_value_t* map, const char* keyword, bool* out) {
    return edn_bool_get(edn_map_get_keyword(map, keyword), out);
}

bool edn_get_double(const edn_value_t* map, const char* keyword, double* out) {
    return edn_double_get(edn_map_get_keyword(map, keyword), out);
}

int64_t edn_get_int_or(const edn_value_t* map, const char* keyword, int64_t fallback) {
    int64_t value;
    return edn_get_int(map, keyword, &value) ? value : fallback;
}

bool edn_get_bool_or(const edn_value_t* map, const char* keyword, bool fallback) {
    bool value;
    return edn_get_bool(map, keyword, &value) ? value : fallback;
}

double edn_get_double_or(const edn_value_t* map, const char* keyword, double fallback) {
    double value;
    return edn_get_double(map, keyword, &value) ? value : fallback;
}

/* Tagged Literal API */

bool edn_tagged_get(const edn_value_t* value, const char** tag, size_t* tag_length,
                    edn_value_t** tagged_value) {
    if (!value || !tag || !tagged_value || value->type != EDN_TYPE_TAGGED) {
        return false;
    }

    *tag = value->as.tagged.tag;
    if (tag_length)
        *tag_length = value->as.tagged.tag_length;
    *tagged_value = value->as.tagged.value;

    return true;
}

/* External Value API */

typedef struct edn_external_type_entry {
    uint32_t type_id;
    edn_external_equal_fn equal_fn;
    edn_external_hash_fn hash_fn;
    struct edn_external_type_entry* next;
} edn_external_type_entry_t;

/* Simple linked list for external type registry (global) */
static edn_external_type_entry_t* g_external_type_registry = NULL;

bool edn_external_register_type(uint32_t type_id, edn_external_equal_fn equal_fn,
                                edn_external_hash_fn hash_fn) {
    if (!equal_fn) {
        return false;
    }

    EDN_EXT_LOCK_WRITE();

    edn_external_type_entry_t* entry = g_external_type_registry;
    while (entry) {
        if (entry->type_id == type_id) {
            entry->equal_fn = equal_fn;
            entry->hash_fn = hash_fn;
            EDN_EXT_UNLOCK_WRITE();
            return true;
        }
        entry = entry->next;
    }

    entry = malloc(sizeof(edn_external_type_entry_t));
    if (!entry) {
        EDN_EXT_UNLOCK_WRITE();
        return false;
    }

    entry->type_id = type_id;
    entry->equal_fn = equal_fn;
    entry->hash_fn = hash_fn;
    entry->next = g_external_type_registry;
    g_external_type_registry = entry;

    EDN_EXT_UNLOCK_WRITE();
    return true;
}

void edn_external_unregister_type(uint32_t type_id) {
    EDN_EXT_LOCK_WRITE();
    edn_external_type_entry_t** ptr = &g_external_type_registry;
    while (*ptr) {
        if ((*ptr)->type_id == type_id) {
            edn_external_type_entry_t* to_free = *ptr;
            *ptr = (*ptr)->next;
            free(to_free);
            EDN_EXT_UNLOCK_WRITE();
            return;
        }
        ptr = &(*ptr)->next;
    }
    EDN_EXT_UNLOCK_WRITE();
}

edn_external_equal_fn edn_external_lookup_equal(uint32_t type_id) {
    EDN_EXT_LOCK_READ();
    edn_external_type_entry_t* entry = g_external_type_registry;
    while (entry) {
        if (entry->type_id == type_id) {
            edn_external_equal_fn fn = entry->equal_fn;
            EDN_EXT_UNLOCK_READ();
            return fn;
        }
        entry = entry->next;
    }
    EDN_EXT_UNLOCK_READ();
    return NULL;
}

edn_external_hash_fn edn_external_lookup_hash(uint32_t type_id) {
    EDN_EXT_LOCK_READ();
    edn_external_type_entry_t* entry = g_external_type_registry;
    while (entry) {
        if (entry->type_id == type_id) {
            edn_external_hash_fn fn = entry->hash_fn;
            EDN_EXT_UNLOCK_READ();
            return fn;
        }
        entry = entry->next;
    }
    EDN_EXT_UNLOCK_READ();
    return NULL;
}

edn_value_t* edn_external_create(edn_arena_t* arena, void* data, uint32_t type_id) {
    if (!arena) {
        return NULL;
    }

    edn_value_t* value = edn_arena_alloc_value(arena);
    if (!value) {
        return NULL;
    }

    value->type = EDN_TYPE_EXTERNAL;
    value->as.external.data = data;
    value->as.external.type_id = type_id;
    value->arena = arena;

    return value;
}

bool edn_external_get(const edn_value_t* value, void** data, uint32_t* type_id) {
    if (!value || value->type != EDN_TYPE_EXTERNAL) {
        return false;
    }

    if (data)
        *data = value->as.external.data;
    if (type_id)
        *type_id = value->as.external.type_id;

    return true;
}

bool edn_external_is_type(const edn_value_t* value, uint32_t type_id) {
    if (!value || value->type != EDN_TYPE_EXTERNAL) {
        return false;
    }
    return value->as.external.type_id == type_id;
}

/* Metadata API */

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
edn_value_t* edn_value_meta(const edn_value_t* value) {
    if (!value) {
        return NULL;
    }
    return value->metadata;
}

bool edn_value_has_meta(const edn_value_t* value) {
    if (!value) {
        return false;
    }
    return value->metadata != NULL;
}
#endif
