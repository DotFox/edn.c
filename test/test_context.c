#include <string.h>

#include "../src/edn_internal.h"
#include "test_framework.h"

TEST(context_lifetimes) {
    edn_context_t* ctx = edn_context_create();
    assert(ctx);
    edn_result_t owned = edn_read(":owned", 0);
    assert(owned.value);

    char input[] = "{:name \"a\\nb\"}";
    edn_result_t r = edn_context_read(ctx, input, sizeof(input) - 1, NULL);
    assert(r.error == EDN_OK);
    assert_str_eq(edn_string_get(edn_map_get_keyword(r.value, "name"), NULL), "a\nb");
    edn_context_reset(ctx);
    input[8] = 'x';
    r = edn_context_read_document(ctx, input, 0, NULL);
    assert(r.error == EDN_OK);
    assert_str_eq(edn_string_get(edn_map_get_keyword(r.value, "name"), NULL), "x\nb");

    r = edn_context_read_document(ctx, "[1] 2", 0, NULL);
    assert(r.value == NULL && r.error == EDN_ERROR_INVALID_SYNTAX);
    assert_uint_eq(r.error_start.offset, 4);
    r = edn_context_read(ctx, "[1] 2", 0, NULL);
    assert(r.error == EDN_OK && edn_vector_count(r.value) == 1);
    r = edn_context_read(ctx, NULL, 0, NULL);
    assert(r.error == EDN_ERROR_INVALID_SYNTAX);
    r = edn_context_read(ctx, "nil", 0, NULL);
    assert(r.error == EDN_OK && edn_type(r.value) == EDN_TYPE_NIL);

    edn_parse_options_t opts = {0};
    opts.struct_size = sizeof(opts);
    opts.eof_value = owned.value;
    opts.max_depth = 1;
    r = edn_context_read(ctx, "#_ 1", 0, &opts);
    assert(r.error == EDN_OK && r.value == owned.value);
    r = edn_context_read_document(ctx, "#_ 1", 0, &opts);
    assert(r.error == EDN_ERROR_UNEXPECTED_EOF);
    r = edn_context_read_document(ctx, "[[1]]", 0, &opts);
    assert(r.error == EDN_ERROR_MAX_DEPTH_EXCEEDED);
    r = edn_context_read_document(ctx, "[[1]] #_2", 0, NULL);
    assert(r.error == EDN_OK);
    edn_context_destroy(ctx);
    assert(edn_type(owned.value) == EDN_TYPE_KEYWORD);
    edn_free(owned.value);
}

TEST(context_index_reuse) {
    edn_context_t* ctx = edn_context_create();
    assert(ctx);
    char map[] = "{:a 0 :b 1 :c 2 :d 3 :e 4 :f 5 :g 6 :h 7 :i 8 :j 9 :k 10 :l 11 :m 12 "
                 ":n 13 :o 14 :p 15 :q 16}";
    edn_result_t r = edn_context_read(ctx, map, 0, NULL);
    assert(r.error == EDN_OK && edn_map_get_keyword(r.value, "a"));
    edn_context_reset(ctx);
    map[2] = 'q';
    r = edn_context_read(ctx, map, 0, NULL);
    assert(r.error == EDN_ERROR_DUPLICATE_KEY);
    map[2] = 'z';
    r = edn_context_read(ctx, map, 0, NULL);
    assert(r.error == EDN_OK && edn_map_get_keyword(r.value, "z"));
    assert(!edn_map_get_keyword(r.value, "a"));
    edn_context_destroy(ctx);
}

TEST(context_retention) {
    edn_context_t* ctx = edn_context_create();
    assert(ctx);
    char input[8194];
    input[0] = '[';
    for (size_t i = 1; i < sizeof(input) - 1; i += 2) {
        input[i] = '1';
        input[i + 1] = ' ';
    }
    input[sizeof(input) - 1] = ']';
    edn_result_t r = edn_context_read(ctx, input, sizeof(input), NULL);
    assert(r.error == EDN_OK);
    arena_block_t* first = ctx->arena->first;
    arena_block_t* second = first->next;
    assert(second && second->next);
    for (size_t i = 0; i < 4; i++) {
        input[1] = (char) ('0' + i);
        r = edn_context_read(ctx, input, sizeof(input), NULL);
        assert(r.error == EDN_OK);
        assert_uint_eq(edn_vector_count(r.value), 4096);
        int64_t number;
        assert(edn_int64_get(edn_vector_get(r.value, 0), &number));
        assert_int_eq(number, i);
        assert_ptr_eq(first->next, second);
    }
    edn_context_set_retention_limit(ctx, first->capacity + second->capacity);
    assert_uint_eq(edn_vector_count(r.value), 4096);
    edn_context_reset(ctx);
    assert_ptr_eq(first->next, second);
    assert(second->next == NULL);
    assert(ctx->arena->current == first && first->used == 0);

    edn_context_set_retention_limit(ctx, 0);
    r = edn_context_read(ctx, "true", 0, NULL);
    assert(r.error == EDN_OK && !first->next);
    r = edn_context_read(ctx, input, sizeof(input) - 1, NULL);
    assert(r.error == EDN_ERROR_UNTERMINATED_COLLECTION);
    edn_context_reset(ctx);
    assert(!first->next);
    edn_context_destroy(ctx);
}

TEST(context_block_sizes) {
    edn_context_t* ctx = edn_context_create();
    assert(ctx);
    edn_arena_t* arena = ctx->arena;
    assert(edn_arena_alloc(arena, ARENA_MEDIUM_SIZE));
    void* large = edn_arena_alloc(arena, ARENA_LARGE_SIZE);
    assert(large);

    edn_context_reset(ctx);
    assert_ptr_eq(edn_arena_alloc(arena, ARENA_LARGE_SIZE), large);
    assert(arena->current == arena->first->next);
    assert(edn_arena_alloc(arena, 1));

    edn_context_reset(ctx);
    assert(edn_arena_alloc(arena, ARENA_LARGE_SIZE * 5));
    edn_context_reset(ctx);
    assert(!arena->first->next);
    edn_context_destroy(ctx);
}

static edn_context_t* active;

static edn_value_t* nested_reader(edn_value_t* value, edn_arena_t* arena, const char** message) {
    (void) arena;
    edn_result_t nested = edn_context_read(active, "[2]", 0, NULL);
    if (nested.error != EDN_ERROR_INVALID_STATE) {
        *message = "Recursive read should fail";
        return NULL;
    }
    return value;
}

TEST(context_readers) {
    assert(edn_context_read(NULL, "1", 0, NULL).error == EDN_ERROR_INVALID_ARGUMENT);
    edn_context_reset(NULL);
    edn_context_destroy(NULL);
    active = edn_context_create();
    assert(active);
    edn_parse_options_t opts = {0};
    opts.struct_size = sizeof(opts);
    opts.reader_registry = edn_reader_registry_create();
    assert(opts.reader_registry);
    assert(edn_reader_register(opts.reader_registry, "nested", nested_reader));
    edn_result_t r = edn_context_read_document(active, "[1 #nested 2 3]", 0, &opts);
    assert(r.error == EDN_OK && edn_vector_count(r.value) == 3);
    edn_reader_registry_destroy(opts.reader_registry);
    edn_context_destroy(active);
}

int main(void) {
    RUN_TEST(context_lifetimes);
    RUN_TEST(context_index_reuse);
    RUN_TEST(context_retention);
    RUN_TEST(context_block_sizes);
    RUN_TEST(context_readers);
    TEST_SUMMARY("reader contexts");
}
