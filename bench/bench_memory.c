#include "bench_alloc.h"
#undef malloc
#undef calloc
#undef realloc
#undef free

#include <string.h>

#include "../src/edn_internal.h"
#include "bench_data.h"

typedef union {
#ifdef _MSC_VER
    /* MSVC C lacks max_align_t. Keep the payload at a 16-byte offset from malloc's result. */
    unsigned char padding[16];
#else
    max_align_t alignment;
#endif
    size_t size;
} allocation_t;

static struct {
    size_t calls;
    size_t requested;
    size_t live;
    size_t peak;
} stats;

void bench_free(void* ptr) {
    if (ptr) {
        allocation_t* header = (allocation_t*) ptr - 1;
        stats.live -= header->size;
        free(header);
    }
}

void* bench_realloc(void* ptr, size_t size) {
    if (size > SIZE_MAX - sizeof(allocation_t)) {
        return NULL;
    }
    allocation_t* old = ptr ? (allocation_t*) ptr - 1 : NULL;
    size_t previous = old ? old->size : 0;
    allocation_t* header = realloc(old, sizeof(*header) + size);
    if (!header) {
        return NULL;
    }
    header->size = size;
    stats.calls++;
    stats.requested += size;
    stats.live = stats.live - previous + size;
    if (stats.live > stats.peak) {
        stats.peak = stats.live;
    }
    return header + 1;
}

void* bench_malloc(size_t size) {
    return bench_realloc(NULL, size);
}

void* bench_calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) {
        return NULL;
    }
    void* ptr = bench_malloc(count * size);
    if (ptr) {
        memset(ptr, 0, count * size);
    }
    return ptr;
}

static size_t arena_used(const edn_value_t* root) {
    size_t used = 0;
    if (root->arena) {
        for (arena_block_t* block = root->arena->first; block; block = block->next) {
            used += block->used;
        }
    }
    return used;
}

static void check_result(const char* name, edn_result_t r, int lookup) {
    if (r.error != EDN_OK) {
        fprintf(stderr, "%s: %s\n", name, r.error_message);
        exit(EXIT_FAILURE);
    }
    if (lookup && !edn_map_get_keyword(r.value, "k000000")) {
        fprintf(stderr, "%s: key missing\n", name);
        exit(EXIT_FAILURE);
    }
}

static void measure(const char* name, const char* data, size_t size, int lookup) {
    edn_context_t* ctx = edn_context_create();
    if (!ctx) {
        exit(EXIT_FAILURE);
    }
    check_result(name, edn_context_read(ctx, data, size, NULL), lookup);
    size_t before = stats.calls;
    check_result(name, edn_context_read(ctx, data, size, NULL), lookup);
    size_t warm_calls = stats.calls - before;
    edn_context_destroy(ctx);
    if (stats.live != 0) {
        fprintf(stderr, "%s: %zu bytes still live after edn_context_destroy\n", name, stats.live);
        exit(EXIT_FAILURE);
    }

    memset(&stats, 0, sizeof(stats));
    edn_result_t r = edn_read(data, size);
    check_result(name, r, lookup);
    printf("%-24s %8zu %6zu %10zu %10zu %10zu %10zu %8.2f %10zu\n", name, size, stats.calls,
           stats.requested, stats.peak, stats.live, arena_used(r.value),
           (double) stats.requested / size, warm_calls);
    edn_free(r.value);
    if (stats.live != 0) {
        fprintf(stderr, "%s: %zu bytes still live after edn_free\n", name, stats.live);
        exit(EXIT_FAILURE);
    }
}

static edn_reader_action_t read_string(const edn_event_t* event, void* context) {
    if (event->kind == EDN_EVENT_BEGIN)
        return *(edn_reader_action_t*) context;
    if (event->kind == EDN_EVENT_VALUE && !edn_string_get(event->value, NULL))
        return EDN_READER_ABORT;
    return EDN_READER_CONTINUE;
}

static void measure_retention(const char* label, size_t limit, edn_reader_action_t action) {
    char chunk[4096];
    memset(chunk, 'x', sizeof(chunk));
    memset(&stats, 0, sizeof(stats));
    edn_reader_options_t options = {.struct_size = sizeof(options), .retention_limit = limit};
    edn_reader_t* reader = edn_reader_create_with_options(read_string, &action, &options);
    if (!reader)
        exit(EXIT_FAILURE);
    size_t initial = stats.live;
    check_result(label, edn_reader_feed(reader, "[\"", 2), 0);
    for (size_t i = 0; i < 32; i++)
        check_result(label, edn_reader_feed(reader, chunk, sizeof(chunk)), 0);
    check_result(label, edn_reader_feed(reader, "\"", 1), 0);
    printf("%-24s %10zu %10zu %10zu\n", label, initial, stats.peak, stats.live);
    if ((limit == ARENA_INITIAL_SIZE && stats.live != initial) ||
        (action == EDN_READER_SKIP_NEXT && stats.peak != initial)) {
        fprintf(stderr, "%s: unexpected token allocation or retention\n", label);
        exit(EXIT_FAILURE);
    }
    check_result(label, edn_reader_feed(reader, "]", 1), 0);
    check_result(label, edn_reader_finish(reader), 0);
    edn_reader_destroy(reader);
    if (stats.live) {
        fprintf(stderr, "%s: %zu bytes still live after edn_reader_destroy\n", label, stats.live);
        exit(EXIT_FAILURE);
    }
}

int main(void) {
    const char* files[] = {"basic_10.edn",     "basic_1000.edn",     "basic_100000.edn",
                           "ints_1400.edn",    "keywords_10000.edn", "strings_1000.edn",
                           "nested_100000.edn"};
    printf("EDN reader allocations per document (bytes)\n");
    printf("%-24s %8s %6s %10s %10s %10s %10s %8s %10s\n", "Input", "Bytes", "Calls", "Requested",
           "Peak", "Retained", "Arena used", "Req/B", "Warm calls");
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        size_t size;
        char* data = bench_read_file(files[i], &size);
        measure(files[i], data, size, 0);
        free(data);
    }
    const size_t counts[] = {16, 17, 256, 4096};
    for (size_t i = 0; i < sizeof(counts) / sizeof(counts[0]); i++) {
        size_t size;
        char* data = bench_make_map(counts[i], &size);
        char name[48];
        snprintf(name, sizeof(name), "map %zu", counts[i]);
        measure(name, data, size, 0);
        snprintf(name, sizeof(name), "map %zu + lookup", counts[i]);
        measure(name, data, size, 1);
        free(data);
    }
    puts("\nEvent reader, 128 KiB string in 4 KiB chunks (bytes)");
    printf("%-24s %10s %10s %10s\n", "Retention limit", "Initial", "Peak", "Retained");
    measure_retention("Default", 0, EDN_READER_CONTINUE);
    measure_retention("16 KiB", ARENA_INITIAL_SIZE, EDN_READER_CONTINUE);
    measure_retention("Default, skipped", 0, EDN_READER_SKIP_NEXT);
    return 0;
}
