/**
 * EDN.C - Identifier parsing (symbols and keywords)
 */

#include <string.h>

#include "edn_internal.h"

static bool scan_identifier(const char* start, const char* end, edn_name_t* id) {
    edn_identifier_scan_result_t scan = edn_simd_scan_identifier(start, end);
    if (scan.end == start || scan.has_adjacent_colons ||
        (scan.end < end && is_invalid_constituent((unsigned char) *scan.end)))
        return false;

    const char* slash = scan.first_slash;
    const char* first = *start == ':' ? start + 1 : start;
    if (slash && scan.end - start > 1) {
        if (slash == start || slash + 1 == scan.end)
            return false;
        id->namespace = first;
        id->ns_length = slash - first;
        id->name = slash + 1;
    } else {
        id->namespace = NULL;
        id->ns_length = 0;
        id->name = first;
    }
    id->name_length = scan.end - id->name;
    return true;
}

static const char* identifier_error(const edn_name_t* id, bool keyword) {
    const char* first = id->namespace ? id->namespace : id->name;
    size_t length = id->namespace ? id->ns_length : id->name_length;
    if (!length) {
        if (!keyword)
            return "Empty symbol";
        return id->namespace ? "Empty namespace in keyword" : "Empty keyword name";
    }
    if (*first == ':')
        return "Invalid identifier";
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    if (id->ns_length && id->namespace[id->ns_length - 1] == ':')
        return "A namespace cannot end with ':'";
    if (id->name_length && id->name[id->name_length - 1] == ':')
        return "An identifier cannot end with ':'";
#else
    if (!keyword && *first == '.' && length > 1 && first[1] >= '0' && first[1] <= '9')
        return "A symbol cannot start with a dot followed by a digit";
#endif
    return NULL;
}

static edn_type_t symbol_type(const edn_name_t* id) {
    if (!id->namespace) {
        if (id->name_length == 3 && memcmp(id->name, "nil", 3) == 0)
            return EDN_TYPE_NIL;
        if ((id->name_length == 4 && memcmp(id->name, "true", 4) == 0) ||
            (id->name_length == 5 && memcmp(id->name, "false", 5) == 0))
            return EDN_TYPE_BOOL;
    }
    return EDN_TYPE_SYMBOL;
}

bool edn_valid_tag(const char* tag, size_t length) {
    edn_name_t id;
    return length && is_tag_start((unsigned char) *tag) &&
           scan_identifier(tag, tag + length, &id) && id.name + id.name_length == tag + length &&
           !identifier_error(&id, false) && symbol_type(&id) == EDN_TYPE_SYMBOL;
}

/* The emitter receives separate slices. Only the first slash splits a namespace,
 * and only the start of the entire token participates in reader dispatch. */
bool edn_valid_identifier(const edn_name_t* id, bool keyword) {
    const char* first = id->namespace ? id->namespace : id->name;
    size_t length = id->namespace ? id->ns_length : id->name_length;
    if (identifier_error(id, keyword))
        return false;
    if (!keyword &&
        edn_atom_type(edn_char_type((unsigned char) *first), first, length) != CHAR_TYPE_IDENTIFIER)
        return false;

    edn_name_t part;
    if (!scan_identifier(first, first + length, &part) || part.namespace ||
        part.name_length != length)
        return false;
    if (*first == '/')
        return !keyword && !id->namespace;
    if (!id->namespace)
        return keyword || symbol_type(id) == EDN_TYPE_SYMBOL;

    const char* end = id->name + id->name_length;
    edn_identifier_scan_result_t name = edn_simd_scan_identifier(id->name, end);
    return id->name_length && name.end == end && !name.has_adjacent_colons;
}

edn_value_t* edn_read_identifier(edn_parser_t* parser) {
    const char* start = parser->current;
    edn_name_t id;
    if (!scan_identifier(start, parser->end, &id)) {
        const char* end = start;
        while (end < parser->end && !is_delimiter((unsigned char) *end))
            end++;
        edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX, "Invalid identifier", start, end);
        return NULL;
    }
    parser->current = id.name + id.name_length;
    bool keyword = *start == ':';
    const char* error = identifier_error(&id, keyword);
    if (error) {
        edn_parser_set_error(parser, EDN_ERROR_INVALID_SYNTAX, error, start, parser->current);
        return NULL;
    }

    edn_value_t* value = edn_arena_alloc_value(parser->arena);
    if (!value) {
        edn_parser_set_error(parser, EDN_ERROR_OUT_OF_MEMORY, "Out of memory allocating identifier",
                             start, parser->current);
        return NULL;
    }
    value->arena = parser->arena;
    value->source_start = start - parser->input;
    value->source_end = parser->current - parser->input;
    value->type = keyword ? EDN_TYPE_KEYWORD : symbol_type(&id);
    switch (value->type) {
        case EDN_TYPE_KEYWORD:
            value->as.keyword = id;
            break;
        case EDN_TYPE_SYMBOL:
            value->as.symbol = id;
            break;
        case EDN_TYPE_BOOL:
            value->as.boolean = *start == 't';
            break;
        default:
            break;
    }
    return value;
}
