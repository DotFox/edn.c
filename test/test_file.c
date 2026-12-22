#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/edn.h"
#include "test_framework.h"

static edn_result_t read_text(const char* text, const edn_parse_options_t* options) {
    FILE* fp = tmpfile();
    if (!fp || fputs(text, fp) == EOF) {
        perror("temporary file");
        exit(EXIT_FAILURE);
    }
    rewind(fp);
    edn_result_t result = edn_read_file(fp, options);
    fclose(fp);
    return result;
}

TEST(stream_ownership) {
    FILE* fp = tmpfile();
    assert(fp);
    const char prefix[] = "skip\n";
    const char document[] = "{:name \"A\\nB\" :port 8080}";
    assert(fputs(prefix, fp) >= 0);
    assert(fputs(document, fp) >= 0);
    rewind(fp);
    char skipped[sizeof(prefix)];
    assert(fgets(skipped, sizeof(skipped), fp));
    edn_result_t r = edn_read_file(fp, NULL);
    assert(r.error == EDN_OK);
    assert(feof(fp));
    rewind(fp);
    assert(fputs("changed", fp) >= 0);
    assert(fclose(fp) == 0);

    size_t start, end;
    assert(edn_source_position(r.value, &start, &end));
    assert_uint_eq(start, 0);
    assert_uint_eq(end, sizeof(document) - 1);
    assert_str_eq(edn_string_get(edn_map_get_keyword(r.value, "name"), NULL), "A\nB");
    assert_int_eq(edn_get_int_or(r.value, "port", 0), 8080);
    edn_free(r.value);
}

TEST(file_document_rules) {
    edn_result_t r = read_text("", NULL);
    assert(r.error == EDN_ERROR_UNEXPECTED_EOF && !r.value);
    r = read_text("[1]\n 2", NULL);
    assert(r.error == EDN_ERROR_INVALID_SYNTAX && !r.value);
    assert_uint_eq(r.error_start.line, 2);
    assert_uint_eq(r.error_start.column, 2);
    assert_uint_eq(r.error_start.offset, 5);
    r = read_text("nil ; comment\n #_ [2 3]", NULL);
    assert(r.error == EDN_OK && edn_is_nil(r.value));
    edn_free(r.value);
}

TEST(file_options) {
    edn_result_t sentinel = edn_read(":eof", 0);
    assert(sentinel.error == EDN_OK);
    edn_parse_options_t opts = {0};
    opts.struct_size = sizeof(opts);
    opts.eof_value = sentinel.value;
    opts.max_depth = 1;
    opts.default_reader_mode = EDN_DEFAULT_READER_UNWRAP;
    edn_result_t r = read_text("#_1", &opts);
    assert(r.error == EDN_ERROR_UNEXPECTED_EOF && !r.value);
    r = read_text("[[1]]", &opts);
    assert(r.error == EDN_ERROR_MAX_DEPTH_EXCEEDED);
    r = read_text("#tag \"hello\"", &opts);
    assert(r.error == EDN_OK && edn_string_equals(r.value, "hello"));
    edn_free(r.value);
    edn_free(sentinel.value);
}

TEST(file_growth) {
    const size_t sizes[] = {16383, 16384, 16385, 65536, 65537, 150001};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        FILE* fp = tmpfile();
        assert(fp);
        assert(fputc('"', fp) != EOF);
        for (size_t j = 1; j < sizes[i] - 1; j++) {
            assert(fputc('a' + (int) (j % 26), fp) != EOF);
        }
        assert(fputc('"', fp) != EOF);
        rewind(fp);
        edn_result_t r = edn_read_file(fp, NULL);
        fclose(fp);
        assert(r.error == EDN_OK);
        size_t length;
        const char* data = edn_string_get(r.value, &length);
        assert(data);
        assert_uint_eq(length, sizes[i] - 2);
        for (size_t j = 0; j < length; j++) {
            assert(data[j] == 'a' + (int) ((j + 1) % 26));
        }
        edn_free(r.value);
    }
}

TEST(file_embedded_nul) {
    const char bytes[] = {'"', 'a', 0, 'b', '"'};
    FILE* fp = tmpfile();
    assert(fp);
    assert_uint_eq(fwrite(bytes, 1, sizeof(bytes), fp), sizeof(bytes));
    rewind(fp);
    edn_result_t r = edn_read_file(fp, NULL);
    fclose(fp);
    assert(r.error == EDN_OK);
    size_t length;
    const char* data = edn_string_get(r.value, &length);
    assert(data && length == 3 && memcmp(data, bytes + 1, length) == 0);
    edn_free(r.value);
}

TEST(read_path) {
    const char* path = "edn-test-config.edn";
    FILE* fp = fopen(path, "wbx");
    assert(fp);
    assert(fputs("{:host \"localhost\"}", fp) >= 0);
    assert(fclose(fp) == 0);
    edn_result_t r = edn_read_path(path, NULL);
    assert(remove(path) == 0);
    assert(r.error == EDN_OK);
    assert(edn_string_equals(edn_map_get_keyword(r.value, "host"), "localhost"));
    edn_free(r.value);

    r = edn_read_path(path, NULL);
    assert(r.error == EDN_ERROR_IO_FAILURE && !r.value && r.error_message);
    assert(edn_read_path(NULL, NULL).error == EDN_ERROR_INVALID_ARGUMENT);
    assert(edn_read_file(NULL, NULL).error == EDN_ERROR_INVALID_ARGUMENT);
}

int main(void) {
    RUN_TEST(stream_ownership);
    RUN_TEST(file_document_rules);
    RUN_TEST(file_options);
    RUN_TEST(file_growth);
    RUN_TEST(file_embedded_nul);
    RUN_TEST(read_path);
    TEST_SUMMARY("file reader");
}
