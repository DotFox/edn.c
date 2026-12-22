/**
 * EDN.C - Collection parsers
 */

#include <stdint.h>
#include <string.h>

#include "edn_internal.h"

/* Nested builders share a stack. Keep emptied pages for subsequent siblings. */
static edn_collection_page_t* next_page(edn_parser_t* parser) {
    edn_collection_page_t* page = parser->page;
    if (!page->next) {
        page->next = edn_arena_alloc(parser->arena, sizeof(*page));
        if (!page->next) {
            return NULL;
        }
        page->next->prev = page;
        page->next->next = NULL;
        page->next->used = 0;
    }
    parser->page = page->next;
    return parser->page;
}

/* A map pair must stay on the same page, even when its parent left one slot free. */
static inline edn_value_t** reserve_items(edn_parser_t* parser, size_t width) {
    edn_collection_page_t* page = parser->page;
    if (page->used + width > EDN_COLLECTION_PAGE_SIZE) {
        page = next_page(parser);
        if (!page) {
            return NULL;
        }
    }
    edn_value_t** items = page->items + page->used;
    page->used += width;
    return items;
}

static inline edn_value_t* finish_collection(edn_parser_t* parser, size_t count, edn_type_t type,
                                             const char* value_start) {
    size_t width = type == EDN_TYPE_MAP ? 2 : 1;
    edn_value_t* value = edn_arena_alloc_value_with_items(parser->arena, count, width);
    if (!value) {
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY, "Out of memory allocating collection",
                             value_start, parser->current);
        return NULL;
    }

    value->type = type;
    value->arena = parser->arena;
    value->source_start = value_start - parser->input;
    value->source_end = parser->current - parser->input;

    edn_value_t** items = (edn_value_t**) (value + 1);
    if (type == EDN_TYPE_MAP) {
        value->as.map.keys = items;
        value->as.map.values = items + count;
        value->as.map.count = count;
    } else {
        value->as.list.elements = items;
        value->as.list.count = count;
    }

    size_t remaining = count;
    while (remaining) {
        edn_collection_page_t* page = parser->page;
        size_t n = page->used / width;
        if (n > remaining) {
            n = remaining;
        }
        remaining -= n;
        page->used -= n * width;
        edn_value_t** src = page->items + page->used;
        if (type == EDN_TYPE_MAP) {
            for (size_t i = 0; i < n; i++) {
                items[remaining + i] = src[2 * i];
                items[count + remaining + i] = src[2 * i + 1];
            }
        } else {
            memcpy(items + remaining, src, n * sizeof(*items));
        }
        if (!page->used && page->prev) {
            parser->page = page->prev;
        }
    }
    return value;
}

edn_value_t* edn_read_list(edn_parser_t* parser) {
    const char* value_start = parser->current;

    parser->current++;
    if (!edn_enter_depth(parser)) {
        return NULL;
    }

    size_t count = 0;

    while (true) {
        edn_value_t* element = edn_read_value(parser);
        if (element == NULL) {
            break;
        }

        edn_value_t** slot = reserve_items(parser, 1);
        if (!slot) {
            edn_leave_depth(parser);
            edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                 "Out of memory while building list", value_start, parser->current);
            return NULL;
        }
        *slot = element;
        count++;
    }

    if (parser->error != EDN_OK) {
        if (parser->error == EDN_ERROR_UNEXPECTED_EOF) {
            edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                                 "Unterminated list (missing ')')", value_start, parser->current);
        }
        edn_leave_depth(parser);
        return NULL;
    }

    if (parser->current >= parser->end) {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                             "Unterminated list (missing ')')", value_start, parser->current);
        return NULL;
    }

    if (*parser->current != ')') {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNMATCHED_DELIMITER,
                             "Mismatched closing delimiter in list", value_start,
                             parser->current + 1);
        return NULL;
    }

    parser->current++;
    edn_leave_depth(parser);
    return finish_collection(parser, count, EDN_TYPE_LIST, value_start);
}

edn_value_t* edn_read_vector(edn_parser_t* parser) {
    const char* value_start = parser->current;

    parser->current++;
    if (!edn_enter_depth(parser)) {
        return NULL;
    }

    size_t count = 0;

    while (true) {
        edn_value_t* element = edn_read_value(parser);
        if (element == NULL) {
            break;
        }

        edn_value_t** slot = reserve_items(parser, 1);
        if (!slot) {
            edn_leave_depth(parser);
            edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                 "Out of memory while building vector", value_start,
                                 parser->current);
            return NULL;
        }
        *slot = element;
        count++;
    }

    if (parser->error != EDN_OK) {
        if (parser->error == EDN_ERROR_UNEXPECTED_EOF) {
            edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                                 "Unterminated vector (missing ']')", value_start, parser->current);
        }
        edn_leave_depth(parser);
        return NULL;
    }

    if (parser->current >= parser->end) {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                             "Unterminated vector (missing ']')", value_start, parser->current);
        return NULL;
    }

    if (*parser->current != ']') {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNMATCHED_DELIMITER,
                             "Mismatched closing delimiter in vector", value_start,
                             parser->current + 1);
        return NULL;
    }

    parser->current++;
    edn_leave_depth(parser);
    return finish_collection(parser, count, EDN_TYPE_VECTOR, value_start);
}

edn_value_t* edn_read_set(edn_parser_t* parser) {
    const char* value_start = parser->current;

    parser->current += 2;
    if (!edn_enter_depth(parser)) {
        return NULL;
    }

    size_t count = 0;

    while (true) {
        edn_value_t* element = edn_read_value(parser);
        if (element == NULL) {
            break;
        }

        edn_value_t** slot = reserve_items(parser, 1);
        if (!slot) {
            edn_leave_depth(parser);
            edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                 "Out of memory while building set", value_start, parser->current);
            return NULL;
        }
        *slot = element;
        count++;
    }

    if (parser->error != EDN_OK) {
        if (parser->error == EDN_ERROR_UNEXPECTED_EOF) {
            edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                                 "Unterminated set (missing '}')", value_start, parser->current);
        }
        edn_leave_depth(parser);
        return NULL;
    }

    if (parser->current >= parser->end) {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                             "Unterminated set (missing '}')", value_start, parser->current);
        return NULL;
    }

    if (*parser->current != '}') {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNMATCHED_DELIMITER,
                             "Mismatched closing delimiter in set", value_start,
                             parser->current + 1);
        return NULL;
    }

    parser->current++;
    edn_leave_depth(parser);
    edn_value_t* value = finish_collection(parser, count, EDN_TYPE_SET, value_start);
    if (value && value->as.set.count > 1 &&
        edn_has_duplicates(value->as.set.elements, value->as.set.count)) {
        edn_parser_set_error(parser, EDN_ERROR_DUPLICATE_ELEMENT, "Set contains duplicate elements",
                             value_start, parser->current);
        return NULL;
    }
    return value;
}

static edn_value_t* edn_read_map_internal(edn_parser_t* parser, const char* value_start,
                                          const char* ns_name, size_t ns_length) {
    parser->current++;
    if (!edn_enter_depth(parser)) {
        return NULL;
    }

    size_t count = 0;

    while (true) {
        edn_value_t* key = edn_read_value(parser);
        if (key == NULL) {
            if (parser->error != EDN_OK) {
                if (parser->error == EDN_ERROR_UNEXPECTED_EOF) {
                    edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                                         ns_name != NULL
                                             ? "Unterminated namespaced map (missing '}')"
                                             : "Unterminated map (missing '}')",
                                         value_start, parser->current);
                }
                edn_leave_depth(parser);
                return NULL;
            }
            break;
        }

        edn_value_t* value = edn_read_value(parser);
        if (value == NULL) {
            edn_leave_depth(parser);
            if (parser->error == EDN_OK) {
                edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX,
                                     "Map has odd number of elements (key without value)",
                                     value_start, parser->current);
            } else if (parser->error == EDN_ERROR_UNEXPECTED_EOF) {
                edn_parser_set_error(parser, EDN_ERROR_UNTERMINATED_COLLECTION,
                                     ns_name != NULL ? "Unterminated namespaced map (missing '}')"
                                                     : "Unterminated map (missing '}')",
                                     value_start, parser->current);
            }
            return NULL;
        }

        edn_value_t* final_key = key;

        if (ns_name != NULL && key->type == EDN_TYPE_KEYWORD) {
            if (key->as.keyword.namespace == NULL) {
                final_key = edn_arena_alloc_value(parser->arena);
                if (final_key == NULL) {
                    edn_leave_depth(parser);
                    edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                         "Out of memory allocating namespaced keyword", value_start,
                                         parser->current);
                    return NULL;
                }

                final_key->type = EDN_TYPE_KEYWORD;
                final_key->as.keyword.namespace = ns_name;
                final_key->as.keyword.ns_length = ns_length;
                final_key->as.keyword.name = key->as.keyword.name;
                final_key->as.keyword.name_length = key->as.keyword.name_length;
                final_key->arena = parser->arena;
            } else if (key->as.keyword.ns_length == 1 && key->as.keyword.namespace[0] == '_') {
                final_key = edn_arena_alloc_value(parser->arena);
                if (final_key == NULL) {
                    edn_leave_depth(parser);
                    edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                         "Out of memory allocating keyword", value_start,
                                         parser->current);
                    return NULL;
                }

                final_key->type = EDN_TYPE_KEYWORD;
                final_key->as.keyword.namespace = NULL;
                final_key->as.keyword.ns_length = 0;
                final_key->as.keyword.name = key->as.keyword.name;
                final_key->as.keyword.name_length = key->as.keyword.name_length;
                final_key->arena = parser->arena;
            }
        }

        if (ns_name != NULL && key->type == EDN_TYPE_SYMBOL) {
            if (key->as.symbol.namespace == NULL) {
                final_key = edn_arena_alloc_value(parser->arena);
                if (final_key == NULL) {
                    edn_leave_depth(parser);
                    edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                         "Out of memory allocating namespaced symbol", value_start,
                                         parser->current);
                    return NULL;
                }

                final_key->type = EDN_TYPE_SYMBOL;
                final_key->as.symbol.namespace = ns_name;
                final_key->as.symbol.ns_length = ns_length;
                final_key->as.symbol.name = key->as.symbol.name;
                final_key->as.symbol.name_length = key->as.symbol.name_length;
                final_key->arena = parser->arena;
            } else if (key->as.symbol.ns_length == 1 && key->as.symbol.namespace[0] == '_') {
                final_key = edn_arena_alloc_value(parser->arena);
                if (final_key == NULL) {
                    edn_leave_depth(parser);
                    edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                         "Out of memory allocating symbol", value_start,
                                         parser->current);
                    return NULL;
                }

                final_key->type = EDN_TYPE_SYMBOL;
                final_key->as.symbol.namespace = NULL;
                final_key->as.symbol.ns_length = 0;
                final_key->as.symbol.name = key->as.symbol.name;
                final_key->as.symbol.name_length = key->as.symbol.name_length;
                final_key->arena = parser->arena;
            }
        }

        edn_value_t** pair = reserve_items(parser, 2);
        if (!pair) {
            edn_leave_depth(parser);
            edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY,
                                 "Out of memory while building map", value_start, parser->current);
            return NULL;
        }
        pair[0] = final_key;
        pair[1] = value;
        count++;
    }

    if (parser->current >= parser->end) {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNEXPECTED_EOF,
                             ns_name != NULL ? "Unterminated namespaced map (missing '}')"
                                             : "Unterminated map (missing '}')",
                             value_start, parser->current);
        return NULL;
    }

    if (*parser->current != '}') {
        edn_leave_depth(parser);
        edn_parser_set_error(parser, EDN_ERROR_UNMATCHED_DELIMITER,
                             ns_name != NULL ? "Mismatched closing delimiter in namespaced map"
                                             : "Mismatched closing delimiter in map",
                             value_start, parser->current + 1);
        return NULL;
    }

    parser->current++;
    edn_leave_depth(parser);
    edn_value_t* result = finish_collection(parser, count, EDN_TYPE_MAP, value_start);
    if (result && result->as.map.count > 1 &&
        edn_has_duplicates(result->as.map.keys, result->as.map.count)) {
        edn_parser_set_error(parser, EDN_ERROR_DUPLICATE_KEY,
                             ns_name != NULL ? "Namespaced map contains duplicate keys"
                                             : "Map contains duplicate keys",
                             value_start, parser->current);
        return NULL;
    }
    return result;
}

edn_value_t* edn_read_map(edn_parser_t* parser) {
    const char* value_start = parser->current;
    return edn_read_map_internal(parser, value_start, NULL, 0);
}

#ifdef EDN_ENABLE_CLOJURE_EXTENSION

edn_value_t* edn_read_namespaced_map(edn_parser_t* parser) {
    const char* value_start = parser->current;

    parser->current++;

    edn_value_t* ns_keyword = edn_read_value(parser);
    if (ns_keyword == NULL) {
        /* Parsing failed, error already set */
        return NULL;
    }

    if (ns_keyword->type != EDN_TYPE_KEYWORD) {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX,
                             "Namespaced map must start with a keyword", value_start,
                             parser->current);
        return NULL;
    }

    if (ns_keyword->as.keyword.namespace != NULL) {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX,
                             "Namespaced map keyword cannot have a namespace", value_start,
                             parser->current);
        return NULL;
    }

    const char* ns_name = ns_keyword->as.keyword.name;
    size_t ns_length = ns_keyword->as.keyword.name_length;

    edn_skip_whitespace(parser);

    if (parser->current >= parser->end || *parser->current != '{') {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX,
                             "Namespaced map must be followed by '{'", value_start,
                             parser->current);
        return NULL;
    }

    return edn_read_map_internal(parser, value_start, ns_name, ns_length);
}

#endif /* EDN_ENABLE_CLOJURE_EXTENSION */
