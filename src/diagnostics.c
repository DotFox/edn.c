#include <string.h>

#include "edn_internal.h"

void edn_parser_error_positions(const edn_parser_t* parser, edn_error_position_t base,
                                edn_result_t* result) {
    const char* start = parser->error_start ? parser->error_start : parser->current;
    const char* end = parser->error_end ? parser->error_end : parser->current;
    if (start > parser->end)
        start = parser->end;
    if (end > parser->end)
        end = parser->end;
    if (end < start)
        end = start;
    result->error_start = base;
    edn_advance_position(&result->error_start, parser->input, start);
    result->error_end = result->error_start;
    edn_advance_position(&result->error_end, start, end);
}

const char* edn_unmatched_delimiter(char c) {
    if (c == ')')
        return "Unmatched closing delimiter ')'";
    if (c == ']')
        return "Unmatched closing delimiter ']'";
    return "Unmatched closing delimiter '}'";
}

const char* edn_unterminated_collection(edn_type_t type, bool namespaced) {
    switch (type) {
        case EDN_TYPE_LIST:
            return "Unterminated list (missing ')')";
        case EDN_TYPE_VECTOR:
            return "Unterminated vector (missing ']')";
        case EDN_TYPE_SET:
            return "Unterminated set (missing '}')";
        default:
            return namespaced ? "Unterminated namespaced map (missing '}')"
                              : "Unterminated map (missing '}')";
    }
}

const char* edn_mismatched_delimiter(edn_type_t type, bool namespaced) {
    switch (type) {
        case EDN_TYPE_LIST:
            return "Mismatched closing delimiter in list";
        case EDN_TYPE_VECTOR:
            return "Mismatched closing delimiter in vector";
        case EDN_TYPE_SET:
            return "Mismatched closing delimiter in set";
        default:
            return namespaced ? "Mismatched closing delimiter in namespaced map"
                              : "Mismatched closing delimiter in map";
    }
}

enum { EXCERPT_BYTES = 120 };

/* Keep source coordinates in bytes, but place the caret in display columns. */
static int print_fragment(FILE* stream, const char* ptr, const char* end) {
    int columns = 0;
    while (ptr < end) {
        unsigned char c = (unsigned char) *ptr;
        if (c == '\t') {
            fputs("    ", stream);
            columns += 4;
        } else if (c >= 0x20 && c < 0x7f) {
            fputc(c, stream);
            columns++;
        } else {
            uint32_t codepoint;
            size_t n = edn_decode_utf8_char(ptr, end, &codepoint);
            if (n && codepoint >= 0xa0) {
                fwrite(ptr, 1, n, stream);
                columns++;
                ptr += n;
                continue;
            }
            fprintf(stream, "\\x%02X", (unsigned) c);
            columns += 4;
        }
        ptr++;
    }
    return columns;
}

static void print_excerpt(FILE* stream, const char* input, size_t length, edn_error_position_t pos,
                          size_t end, char expected) {
    int width = 1;
    for (size_t n = pos.line; n >= 10; n /= 10) {
        width++;
    }

    size_t start = pos.offset - (pos.column - 1);
    if (pos.line > 1 && start && input[start - 1] == '\n') {
        size_t last = start - 1;
        if (last && input[last - 1] == '\r') {
            last--;
        }
        size_t first = last;
        while (first && last - first < EXCERPT_BYTES && input[first - 1] != '\n') {
            first--;
        }
        fprintf(stream, "%*zu | ", width, pos.line - 1);
        if (first && input[first - 1] != '\n') {
            fputs("...", stream);
        }
        print_fragment(stream, input + first, input + last);
        fputc('\n', stream);
    }

    fprintf(stream, "%*zu | ", width, pos.line);
    int padding = 0;
    if (pos.offset - start >= EXCERPT_BYTES) {
        start = pos.offset - EXCERPT_BYTES / 2;
        fputs("...", stream);
        padding = 3;
    }
    size_t stop = pos.offset;
    while (stop < length && stop - start < EXCERPT_BYTES && input[stop] != '\n') {
        stop++;
    }
    bool clipped = stop < length && input[stop] != '\n';
    if (stop < length && !clipped && stop > pos.offset && input[stop - 1] == '\r') {
        stop--;
    }
    if (end > stop) {
        end = stop;
    }
    padding += print_fragment(stream, input + start, input + pos.offset);
    int span = print_fragment(stream, input + pos.offset, input + end);
    print_fragment(stream, input + end, input + stop);
    if (clipped) {
        fputs("...", stream);
    }
    fprintf(stream, "\n%*s | %*s^", width, "", padding, "");
    for (int i = 1; i < span; i++) {
        fputc('~', stream);
    }
    if (expected) {
        fprintf(stream, " expected '%c'", expected);
    }
    fputc('\n', stream);
}

int edn_print_error(FILE* stream, const char* source, const char* input, size_t length,
                    const edn_result_t* result) {
    if (!stream || !result) {
        return -EDN_ERROR_INVALID_ARGUMENT;
    }
    if (result->error == EDN_OK) {
        return 0;
    }
    if (input && !length) {
        length = strlen(input);
    }

    edn_error_position_t pos = result->error_start;
    size_t end = result->error_end.offset;
    char expected = 0;
    /* Mismatches span both delimiters. Point at the one to replace. */
    if (result->error == EDN_ERROR_UNMATCHED_DELIMITER && pos.offset < end &&
        result->error_end.column > 1) {
        if (input && end <= length) {
            switch (input[pos.offset]) {
                case '(':
                    expected = ')';
                    break;
                case '[':
                    expected = ']';
                    break;
                case '{':
                case '#':
                    expected = '}';
                    break;
            }
        }
        pos = result->error_end;
        pos.offset--;
        pos.column--;
    } else if (result->error == EDN_ERROR_UNTERMINATED_COLLECTION) {
        pos = result->error_end;
    }

    fprintf(stream, "%s:", source ? source : "<input>");
    if (pos.line && pos.column) {
        fprintf(stream, "%zu:%zu:", pos.line, pos.column);
    }
    fprintf(stream, " error: %s\n", result->error_message ? result->error_message : "Parse error");
    if (input && pos.line && pos.column && pos.offset <= end && end <= length &&
        pos.column - 1 <= pos.offset) {
        print_excerpt(stream, input, length, pos, end, expected);
    }
    return ferror(stream) ? -EDN_ERROR_IO_FAILURE : 0;
}
