#include <string.h>

#include "edn_internal.h"

typedef enum {
    STREAM_IDLE,
    STREAM_COMMENT,
    STREAM_HASH,
    STREAM_CHARACTER,
    STREAM_ATOM,
    STREAM_TAG,
    STREAM_STRING,
    STREAM_ESCAPE,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    STREAM_NAMESPACE,
#endif
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    STREAM_TWO_QUOTES,
    STREAM_THREE_QUOTES,
    STREAM_BLOCK,
#endif
} stream_state_t;

typedef enum {
    FRAME_ROOT,
    FRAME_COLLECTION,
    FRAME_PREFIX,
    FRAME_DISCARD,
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    FRAME_META,
#endif
} stream_kind_t;

typedef enum { STREAM_DELIVER, STREAM_VALIDATE, STREAM_SKIP } stream_mode_t;

typedef struct {
    stream_kind_t kind;
    stream_mode_t mode;
    edn_type_t type;
    edn_reader_action_t skip;
    bool needs_value, namespaced;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    bool metadata;
#endif
    edn_error_position_t start;
} stream_frame_t;

struct edn_reader {
    edn_event_fn callback;
    void* context;
    edn_context_t* scalars;
    stream_frame_t* frames;
    size_t top, capacity, max_depth, collections;
    stream_state_t state;
    edn_error_position_t pos, start;
    char* token;
    size_t length, allocated, max_token_size, retention_limit;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    edn_error_position_t namespace_start;
#endif
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    unsigned quotes;
    bool escaped;
#endif
    bool busy, done, report_skips, has_escapes;
    edn_result_t result;
};

static void stream_error(edn_reader_t* r, edn_error_t code, const char* message) {
    r->result.error = code;
    r->result.error_message = message;
    r->result.error_start = r->start;
    r->result.error_end = r->pos;
}

static stream_mode_t stream_mode(const edn_reader_t* r) {
    const stream_frame_t* frame = &r->frames[r->top];
    return frame->skip == EDN_READER_CONTINUE ? frame->mode : STREAM_SKIP;
}

static bool stream_check_depth(edn_reader_t* r, stream_kind_t kind) {
    const char* error = edn_depth_error(r->top, r->max_depth);
    if (error) {
        stream_error(r, EDN_ERROR_MAX_DEPTH_EXCEEDED, error);
        edn_error_position_t at = r->pos;
        if (kind == FRAME_DISCARD)
            at = r->start;
        else if (kind == FRAME_PREFIX) {
            at = r->start;
            at.offset++;
            at.column++;
        }
        r->result.error_start = r->result.error_end = at;
        return false;
    }
    return true;
}

static bool stream_push(edn_reader_t* r, stream_kind_t kind, edn_type_t type) {
    if (!stream_check_depth(r, kind))
        return false;
    if (r->top + 1 == r->capacity) {
        size_t n = r->capacity * 2;
        stream_frame_t* frames =
            n <= SIZE_MAX / sizeof(*frames) ? realloc(r->frames, n * sizeof(*frames)) : NULL;
        if (!frames) {
            stream_error(r, EDN_ERROR_OUT_OF_MEMORY, "Out of memory growing reader stack");
            return false;
        }
        r->frames = frames;
        r->capacity = n;
    }
    stream_mode_t mode = stream_mode(r);
    if (kind == FRAME_DISCARD) {
        /* A discard before the next form falls outside a pending SKIP_NEXT. */
        const stream_frame_t* parent = &r->frames[r->top];
        if (parent->mode != STREAM_SKIP && parent->skip != EDN_READER_SKIP_REST)
            mode = STREAM_VALIDATE;
    }
    r->frames[++r->top] =
        (stream_frame_t) {.kind = kind, .mode = mode, .type = type, .start = r->start};
    return true;
}

static void stream_event(edn_reader_t* r, edn_event_kind_t kind, edn_type_t type,
                         const edn_value_t* value, bool key, edn_error_position_t form_start) {
    edn_event_t event = {kind, type, value, r->collections, key, r->start, r->pos, form_start};
    if (kind == EDN_EVENT_SKIPPED)
        event.start = form_start;
    edn_reader_action_t action = r->callback(&event, r->context);
    switch (action) {
        case EDN_READER_CONTINUE:
            break;
        case EDN_READER_SKIP_NEXT:
            if (r->frames[r->top].skip != EDN_READER_SKIP_REST)
                r->frames[r->top].skip = action;
            break;
        case EDN_READER_SKIP_REST:
            for (size_t i = r->top;; i--) {
                r->frames[i].skip = action;
                if (!i || r->frames[i].kind == FRAME_COLLECTION)
                    break;
            }
            break;
        case EDN_READER_ABORT:
            stream_error(r, EDN_ERROR_ABORTED, "Reader callback aborted");
            r->result.error_start = event.start;
            break;
        default:
            stream_error(r, EDN_ERROR_INVALID_ARGUMENT, "Invalid reader callback action");
    }
}

/* A prefixed form occupies one slot in its parent. A discard occupies none,
 * so a pending skip must survive any number of intervening discards. */
static void stream_complete(edn_reader_t* r, edn_event_kind_t event, edn_type_t type,
                            const edn_value_t* value, edn_error_position_t form_start) {
    bool hidden = stream_mode(r) != STREAM_DELIVER;
    bool skipped = false;
    for (;;) {
        stream_frame_t* frame = &r->frames[r->top];
        if (frame->kind == FRAME_DISCARD) {
            r->top--;
            return;
        }
        if (frame->skip != EDN_READER_CONTINUE)
            skipped = true;
        if (frame->skip == EDN_READER_SKIP_NEXT)
            frame->skip = EDN_READER_CONTINUE;
        if (frame->kind == FRAME_PREFIX) {
            form_start = frame->start;
            r->top--;
            continue;
        }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        if (frame->kind == FRAME_META) {
            frame->kind = FRAME_PREFIX;
            frame->metadata = true;
            /* SKIP_REST reports the annotated form once, when its target completes. */
            if (frame->skip == EDN_READER_SKIP_REST)
                return;
        }
#endif
        bool key = false;
        if (frame->type == EDN_TYPE_MAP) {
            key = !frame->needs_value;
            frame->needs_value = key;
        }
        if (!hidden)
            stream_event(r, event, type, value, key, form_start);
        else if (skipped && r->report_skips)
            stream_event(r, EDN_EVENT_SKIPPED, EDN_TYPE_NIL, NULL, key, form_start);
        return;
    }
}

static void stream_open(edn_reader_t* r, edn_type_t type) {
    if (!stream_push(r, FRAME_COLLECTION, type))
        return;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (r->namespace_start.line) {
        r->frames[r->top].start = r->namespace_start;
        r->frames[r->top].namespaced = true;
        r->namespace_start.line = 0;
    }
#endif
    if (stream_mode(r) == STREAM_DELIVER)
        stream_event(r, EDN_EVENT_BEGIN, type, NULL, false, r->start);
    r->collections++;
}

/* The tree reader attributes a missing operand inside a collection to
 * the innermost open collection, even across intervening prefixes. */
static void stream_missing(edn_reader_t* r, edn_error_position_t end) {
    for (size_t i = r->top; i; i--) {
        const stream_frame_t* f = &r->frames[i];
        if (f->kind == FRAME_COLLECTION) {
            stream_error(r, EDN_ERROR_UNTERMINATED_COLLECTION,
                         edn_unterminated_collection(f->type, f->namespaced));
            r->result.error_start = f->start;
            r->result.error_end = end;
            return;
        }
    }
    if (r->state == STREAM_HASH) {
        stream_error(r, EDN_ERROR_UNEXPECTED_EOF,
                     "Unexpected end of input after '#' (expected tag)");
    } else if (end.offset < r->pos.offset) {
        stream_error(r, EDN_ERROR_UNEXPECTED_EOF, "Tagged literal missing value");
        r->result.error_start = r->frames[r->top].start;
        r->result.error_end = end;
    } else {
        stream_error(r, EDN_ERROR_UNEXPECTED_EOF, "Unexpected end of input");
        r->result.error_start = end;
    }
}

static void stream_close(edn_reader_t* r, char c) {
    stream_frame_t* frame = &r->frames[r->top];
    if (frame->kind == FRAME_ROOT) {
        stream_error(r, EDN_ERROR_UNMATCHED_DELIMITER, edn_unmatched_delimiter(c));
        return;
    }
    if (frame->kind == FRAME_DISCARD) {
        stream_error(r, EDN_ERROR_INVALID_DISCARD, "Discard macro missing value");
        r->result.error_start = r->result.error_end = frame->start;
        r->result.error_end.offset += 2;
        r->result.error_end.column += 2;
        return;
    }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (frame->kind == FRAME_META || frame->metadata) {
        stream_error(r, EDN_ERROR_INVALID_SYNTAX,
                     frame->metadata ? "Metadata must be followed by a value"
                                     : "Expected metadata after '^'");
        r->result.error_start = frame->start;
        r->result.error_end = r->start;
        return;
    }
#endif
    if (frame->kind == FRAME_PREFIX) {
        stream_missing(r, r->start);
        return;
    }
    if (frame->needs_value) {
        stream_error(r, EDN_ERROR_INVALID_SYNTAX,
                     "Map has odd number of elements (key without value)");
        r->result.error_start = frame->start;
        r->result.error_end = r->start;
        return;
    }
    edn_type_t type = frame->type;
    char expected = type == EDN_TYPE_LIST ? ')' : type == EDN_TYPE_VECTOR ? ']' : '}';
    if (c != expected) {
        stream_error(r, EDN_ERROR_UNMATCHED_DELIMITER,
                     edn_mismatched_delimiter(type, frame->namespaced));
        r->result.error_start = frame->start;
        return;
    }
    r->collections--;
    r->top--;
    stream_complete(r, EDN_EVENT_END, type, NULL, frame->start);
}

static void stream_advance(edn_reader_t* r, char c) {
    r->pos.offset++;
    if (c == '\n') {
        r->pos.line++;
        r->pos.column = 1;
    } else {
        r->pos.column++;
    }
}

static void stream_size_error(edn_reader_t* r, const char* segment) {
    /* Text block lookahead can extend past the first excess byte. */
    if (r->pos.offset - r->start.offset > r->max_token_size + 1) {
        r->pos = r->start;
        for (size_t i = 0; i <= r->max_token_size; i++)
            stream_advance(r, i < r->length ? r->token[i] : segment[i - r->length]);
    }
    stream_error(r, EDN_ERROR_TOKEN_TOO_LARGE, "Token exceeds maximum size");
}

static void stream_trim(edn_reader_t* r) {
    if (r->allocated > r->retention_limit - ARENA_INITIAL_SIZE) {
        free(r->token);
        r->token = NULL;
        r->allocated = 0;
    }
    edn_arena_t* arena = r->scalars->arena;
    size_t budget = r->retention_limit - r->allocated;
    if (arena->current != arena->first ||
        (arena->first->next && arena->retention_limit != budget)) {
        edn_context_set_retention_limit(r->scalars, budget);
        edn_context_reset(r->scalars);
    } else {
        arena->first->used = 0;
    }
}

static bool stream_save(edn_reader_t* r, const char* data, size_t n) {
    if (!n || stream_mode(r) == STREAM_SKIP)
        return true;
    size_t needed = r->length + n;
    size_t limit = r->max_token_size;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    /* Three quotes may still be an empty string and a new opening quote. */
    if (r->state == STREAM_THREE_QUOTES && limit == 2)
        limit = 3;
#endif
    if (needed > limit) {
        stream_size_error(r, data);
        return false;
    }
    if (needed > r->allocated) {
        size_t capacity = r->allocated ? r->allocated : 64;
        while (capacity < needed) {
            capacity = capacity > SIZE_MAX / 2 ? needed : capacity * 2;
        }
        if (capacity > limit)
            capacity = limit;
        char* token = realloc(r->token, capacity);
        if (!token) {
            stream_error(r, EDN_ERROR_OUT_OF_MEMORY, "Out of memory buffering token");
            return false;
        }
        r->token = token;
        r->allocated = capacity;
    }
    memcpy(r->token + r->length, data, n);
    r->length = needed;
    return true;
}

static edn_value_t* stream_scalar(edn_reader_t* r, const char* data, size_t n) {
    edn_error_position_t start = r->start;
    if (n >= 2 && data[0] == '#' && data[1] != '#') {
        data++;
        n--;
        start.offset++;
        start.column++;
    }
    edn_parser_t parser = edn_parser_init(data, n, r->scalars->arena, NULL);
    edn_value_t* value;
    switch (r->state) {
        case STREAM_STRING:
            value = edn_finish_string(&parser, parser.end - 1, r->has_escapes);
            break;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        case STREAM_BLOCK:
            value = edn_parse_text_block(&parser);
            break;
#endif
        default:
            value = edn_read_atom(&parser, edn_char_type((unsigned char) data[0]));
    }
    if (parser.error) {
        r->result.error = parser.error;
        r->result.error_message = parser.error_message;
        edn_parser_error_positions(&parser, start, &r->result);
        return NULL;
    }
    if (!value || parser.current != parser.end) {
        stream_error(r, EDN_ERROR_INVALID_SYNTAX, "Invalid scalar token");
        return NULL;
    }
    value->source_start = start.offset;
    value->source_end = r->pos.offset;
    return value;
}

static void stream_token(edn_reader_t* r, const char* data, size_t n) {
    stream_state_t state = r->state;
    edn_value_t* value = NULL;
    stream_mode_t mode = stream_mode(r);
    if (mode != STREAM_SKIP) {
        if (r->length) {
            if (!stream_save(r, data, n))
                return;
            data = r->token;
            n = r->length;
            r->length = 0;
        } else if (n > r->max_token_size) {
            stream_size_error(r, data);
            return;
        }
        value = stream_scalar(r, data, n);
        if (!value)
            return;
    }
    r->state = STREAM_IDLE;
    if (state == STREAM_TAG) {
        if (value && value->type != EDN_TYPE_SYMBOL) {
            stream_error(r, EDN_ERROR_INVALID_SYNTAX, "Tagged literal must be a symbol");
        } else if (mode == STREAM_DELIVER) {
            stream_event(r, EDN_EVENT_TAG, value->type, value, false, r->start);
        }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    } else if (state == STREAM_NAMESPACE) {
        if (value && (value->type != EDN_TYPE_KEYWORD || value->as.keyword.namespace)) {
            stream_error(r, EDN_ERROR_INVALID_SYNTAX,
                         "Namespaced map keyword cannot have a namespace");
        } else {
            r->namespace_start = r->start;
            if (stream_mode(r) == STREAM_DELIVER)
                stream_event(r, EDN_EVENT_NAMESPACE, value->type, value, false, r->start);
        }
#endif
    } else {
        stream_complete(r, EDN_EVENT_VALUE, value ? value->type : EDN_TYPE_NIL, value, r->start);
    }
    if (mode != STREAM_SKIP)
        stream_trim(r);
}

static void stream_dispatch(edn_reader_t* r, unsigned char c) {
    edn_hash_kind_t kind = edn_hash_dispatch(c);
    switch (kind) {
        case EDN_HASH_DISCARD:
        case EDN_HASH_SET:
            r->state = STREAM_IDLE;
            if (r->length) {
                r->length = 0;
                stream_trim(r);
            }
            if (kind == EDN_HASH_DISCARD)
                stream_push(r, FRAME_DISCARD, EDN_TYPE_NIL);
            else
                stream_open(r, EDN_TYPE_SET);
            break;
        case EDN_HASH_SYMBOLIC:
            r->state = STREAM_ATOM;
            break;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_HASH_NAMESPACE:
            r->state = STREAM_NAMESPACE;
            break;
#endif
        case EDN_HASH_TAG: {
            if (!stream_push(r, FRAME_PREFIX, EDN_TYPE_NIL))
                return;
            size_t length;
            const char* error = edn_tag_start_error(c, &length);
            if (error) {
                stream_error(r, EDN_ERROR_INVALID_SYNTAX, error);
                r->result.error_end = r->start;
                r->result.error_end.offset += length;
                r->result.error_end.column += length;
                return;
            }
            r->state = STREAM_TAG;
            break;
        }
    }
}

static void stream_start(edn_reader_t* r, unsigned char c) {
    if (c == ';') {
        r->state = STREAM_COMMENT;
        return;
    }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (r->namespace_start.line && c != '{') {
        stream_error(r, EDN_ERROR_INVALID_SYNTAX, "Namespaced map must be followed by '{'");
        r->result.error_start = r->namespace_start;
        r->result.error_end = r->start;
        return;
    }
#endif
    switch (edn_char_type(c)) {
        case CHAR_TYPE_LIST_OPEN:
            stream_open(r, EDN_TYPE_LIST);
            break;
        case CHAR_TYPE_VECTOR_OPEN:
            stream_open(r, EDN_TYPE_VECTOR);
            break;
        case CHAR_TYPE_MAP_OPEN:
            stream_open(r, EDN_TYPE_MAP);
            break;
        case CHAR_TYPE_DELIMITER:
            stream_close(r, c);
            break;
        case CHAR_TYPE_HASH:
            r->state = STREAM_HASH;
            break;
        case CHAR_TYPE_CHARACTER:
            r->state = STREAM_CHARACTER;
            break;
        case CHAR_TYPE_STRING:
            r->has_escapes = false;
            r->state = STREAM_STRING;
            break;
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case CHAR_TYPE_METADATA:
            if (stream_push(r, FRAME_META, EDN_TYPE_NIL) && stream_mode(r) == STREAM_DELIVER)
                stream_event(r, EDN_EVENT_META, EDN_TYPE_NIL, NULL, false, r->start);
            break;
#endif
        default:
            r->state = STREAM_ATOM;
    }
}

/* One byte of lookahead distinguishes a delimiter from an oversized token. */
static inline const char* stream_scan_limit(const edn_reader_t* r, const char* p, const char* end) {
    if (r->max_token_size == PTRDIFF_MAX || stream_mode(r) == STREAM_SKIP)
        return end;
    size_t used = r->pos.offset - r->start.offset;
    size_t remaining = used > r->max_token_size ? 0 : r->max_token_size - used + 1;
    return (size_t) (end - p) > remaining ? p + remaining : end;
}

static const char* stream_string(edn_reader_t* r, const char* p, const char* end,
                                 const char* segment) {
    const char* scan_end = stream_scan_limit(r, p, end);
    bool escapes;
    const char* quote = edn_simd_find_quote(p, scan_end, &escapes);
    r->has_escapes |= escapes;
    const char* limit = quote ? quote + 1 : scan_end;
    edn_advance_position(&r->pos, p, limit);
    if (quote) {
        stream_token(r, segment, (size_t) (limit - segment));
    } else if (scan_end != end) {
        stream_size_error(r, segment);
    } else if (escapes) {
        /* The next chunk starts with an escaped byte after an odd run of backslashes. */
        const char* tail = end;
        while (tail > p && tail[-1] == '\\')
            tail--;
        if ((end - tail) % 2)
            r->state = STREAM_ESCAPE;
    }
    return limit;
}

#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
/* A third quote starts a new string unless a newline confirms a text block. */
static void stream_empty_string(edn_reader_t* r) {
    bool third = r->state == STREAM_THREE_QUOTES;
    if (third) {
        r->pos.offset--;
        r->pos.column--;
    }
    r->length = 0;
    r->state = STREAM_STRING;
    stream_token(r, "\"\"", 2);
    if (third && !r->result.error) {
        r->start = r->pos;
        stream_advance(r, '"');
        r->state = STREAM_STRING;
        stream_save(r, "\"", 1);
    }
}
#endif

static void stream_scan(edn_reader_t* r, const char* p, const char* end) {
    const char* segment = p;
    while (p < end && !r->result.error) {
        unsigned char c = (unsigned char) *p;
        switch (r->state) {
            case STREAM_IDLE:
                if (edn_is_whitespace(c)) {
                    stream_advance(r, *p++);
                    break;
                }
                segment = p;
                r->start = r->pos;
                stream_advance(r, *p++);
                stream_start(r, c);
                break;
            case STREAM_COMMENT: {
                const char* lf = memchr(p, '\n', (size_t) (end - p));
                size_t n = (size_t) ((lf ? lf : end) - p);
                r->pos.offset += n;
                r->pos.column += n;
                p += n;
                if (lf)
                    r->state = STREAM_IDLE;
                break;
            }
            case STREAM_HASH:
                stream_advance(r, *p++);
                stream_dispatch(r, c);
                break;
            case STREAM_CHARACTER:
                stream_advance(r, *p++);
                r->state = STREAM_ATOM;
                break;
            case STREAM_TAG:
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
            case STREAM_NAMESPACE:
#endif
            case STREAM_ATOM: {
                const char* first = p;
                const char* limit = stream_scan_limit(r, p, end);
                while (p < limit && !is_delimiter((unsigned char) *p))
                    p++;
                r->pos.offset += (size_t) (p - first);
                r->pos.column += (size_t) (p - first);
                if (p < end)
                    stream_token(r, segment, (size_t) (p - segment));
                break;
            }
            case STREAM_ESCAPE:
                stream_advance(r, *p++);
                r->state = STREAM_STRING;
                break;
            case STREAM_STRING:
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
                if (c == '"' && r->pos.offset == r->start.offset + 1) {
                    stream_advance(r, *p++);
                    r->state = STREAM_TWO_QUOTES;
                    break;
                }
#endif
                p = stream_string(r, p, end, segment);
                break;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
            case STREAM_TWO_QUOTES:
                if (c == '"') {
                    stream_advance(r, *p++);
                    r->state = STREAM_THREE_QUOTES;
                } else {
                    stream_empty_string(r);
                }
                break;
            case STREAM_THREE_QUOTES:
                if (c == '\n') {
                    r->quotes = 0;
                    r->escaped = false;
                    r->state = STREAM_BLOCK;
                    stream_advance(r, *p++);
                    if (r->max_token_size < 4 && stream_mode(r) != STREAM_SKIP)
                        stream_size_error(r, segment);
                } else {
                    stream_empty_string(r);
                    segment = p;
                }
                break;
            case STREAM_BLOCK:
                stream_advance(r, *p++);
                if (r->pos.offset - r->start.offset > r->max_token_size &&
                    stream_mode(r) != STREAM_SKIP) {
                    stream_size_error(r, segment);
                } else if (c == '\n' && r->pos.line - r->start.line > EDN_TEXT_BLOCK_MAX_LINES &&
                           stream_mode(r) != STREAM_SKIP) {
                    stream_error(r, EDN_ERROR_INVALID_STRING,
                                 "Text block exceeds maximum line count");
                } else if (c != '"') {
                    r->quotes = 0;
                    r->escaped = c == '\\';
                } else if (++r->quotes == 3) {
                    if (!r->escaped)
                        stream_token(r, segment, (size_t) (p - segment));
                    r->quotes = 0;
                    r->escaped = false;
                }
                break;
#endif
        }
    }
    if (!r->result.error && r->state != STREAM_IDLE && r->state != STREAM_COMMENT)
        stream_save(r, segment, (size_t) (p - segment));
}

static void stream_eof(edn_reader_t* r) {
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
    if (r->state == STREAM_TWO_QUOTES || r->state == STREAM_THREE_QUOTES)
        stream_empty_string(r);
    if (r->result.error)
        return;
#endif
    switch (r->state) {
        case STREAM_IDLE:
        case STREAM_COMMENT:
            break;
        case STREAM_ATOM:
        case STREAM_TAG:
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case STREAM_NAMESPACE:
#endif
            stream_token(r, NULL, 0);
            break;
        case STREAM_CHARACTER:
            stream_error(r, EDN_ERROR_INVALID_CHARACTER,
                         "Unexpected end of input in character literal");
            return;
        case STREAM_HASH:
            if (stream_check_depth(r, FRAME_PREFIX))
                stream_missing(r, r->pos);
            return;
#ifdef EDN_ENABLE_EXPERIMENTAL_EXTENSION
        case STREAM_BLOCK:
            stream_error(r, EDN_ERROR_INVALID_STRING,
                         "Unterminated text block (EOF during line parsing)");
            r->result.error_start =
                (edn_error_position_t) {r->pos.offset - (r->pos.column - 1), r->pos.line, 1};
            return;
#endif
        default:
            stream_error(r, EDN_ERROR_INVALID_STRING, "Unterminated string");
            return;
    }
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (!r->result.error && r->namespace_start.line) {
        stream_error(r, EDN_ERROR_INVALID_SYNTAX, "Namespaced map must be followed by '{'");
        r->result.error_start = r->namespace_start;
    }
#endif
    if (!r->result.error && r->top)
        stream_missing(r, r->pos);
}

edn_reader_t* edn_reader_create(edn_event_fn callback, void* context, size_t max_depth) {
    edn_reader_options_t options = {.struct_size = sizeof(options), .max_depth = max_depth};
    return edn_reader_create_with_options(callback, context, &options);
}

edn_reader_t* edn_reader_create_with_options(edn_event_fn callback, void* context,
                                             const edn_reader_options_t* options) {
    if (!callback)
        return NULL;
    edn_reader_t* r = calloc(1, sizeof(*r));
    if (!r)
        return NULL;
    r->capacity = 8;
    r->frames = calloc(r->capacity, sizeof(*r->frames));
    r->scalars = edn_context_create();
    if (!r->frames || !r->scalars) {
        edn_reader_destroy(r);
        return NULL;
    }
    r->callback = callback;
    r->context = context;
    r->max_depth = EDN_DEFAULT_MAX_DEPTH;
    r->max_token_size = PTRDIFF_MAX;
    r->retention_limit = r->scalars->arena->retention_limit;
    if (options) {
        size_t size = options->struct_size ? options->struct_size : sizeof(*options);
        if (size >= offsetof(edn_reader_options_t, max_depth) + sizeof(options->max_depth) &&
            options->max_depth)
            r->max_depth = options->max_depth;
        if (size >= offsetof(edn_reader_options_t, report_skips) + sizeof(options->report_skips))
            r->report_skips = options->report_skips;
        if (size >=
                offsetof(edn_reader_options_t, max_token_size) + sizeof(options->max_token_size) &&
            options->max_token_size && options->max_token_size < PTRDIFF_MAX)
            r->max_token_size = options->max_token_size;
        if (size >= offsetof(edn_reader_options_t, retention_limit) +
                        sizeof(options->retention_limit) &&
            options->retention_limit)
            r->retention_limit = options->retention_limit < ARENA_INITIAL_SIZE
                                     ? ARENA_INITIAL_SIZE
                                     : options->retention_limit;
    }
    r->pos = (edn_error_position_t) {0, 1, 1};
    return r;
}

void edn_reader_destroy(edn_reader_t* r) {
    if (!r || r->busy)
        return;
    free(r->token);
    free(r->frames);
    edn_context_destroy(r->scalars);
    free(r);
}

static edn_result_t stream_read(edn_reader_t* r, const char* input, size_t length, bool finish) {
    if (!r || (!input && length) || length > PTRDIFF_MAX || length >= SIZE_MAX - r->pos.offset)
        return (edn_result_t) {.error = EDN_ERROR_INVALID_ARGUMENT,
                               .error_message = "Invalid reader or input"};
    if (r->busy || r->done)
        return (edn_result_t) {.error = EDN_ERROR_INVALID_STATE,
                               .error_message = "Reader is busy or finished"};
    r->busy = true;
    if (finish)
        stream_eof(r);
    else if (length)
        stream_scan(r, input, input + length);
    r->busy = false;
    r->done = finish || r->result.error;
    if (r->done)
        stream_trim(r);
    return r->result;
}

edn_result_t edn_reader_feed(edn_reader_t* reader, const char* input, size_t length) {
    return stream_read(reader, input, length, false);
}

edn_result_t edn_reader_finish(edn_reader_t* reader) {
    return stream_read(reader, NULL, 0, true);
}
