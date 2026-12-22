#include "bench_data.h"
#include "bench_framework.h"
#include "edn.h"

typedef struct {
    edn_value_t* value;
    edn_write_options_t options;
    char* buffer;
    size_t size;
} writer_t;

static void* write_buffer(void* context) {
    writer_t* ctx = context;
    size_t n = edn_write_buffer(ctx->value, ctx->buffer, ctx->size + 1, &ctx->options);
    return n == ctx->size ? ctx->buffer : NULL;
}

static void* write_string(void* context) {
    writer_t* ctx = context;
    size_t n;
    char* str = edn_write_string(ctx->value, &ctx->options, &n);
    if (str && n != ctx->size) {
        free(str);
        return NULL;
    }
    return str;
}

static void measure(edn_value_t* value, const char* name, size_t indent, bool sort) {
    writer_t ctx = {0};
    ctx.value = value;
    ctx.options.struct_size = sizeof(ctx.options);
    ctx.options.indent = indent;
    ctx.options.sort_unordered = sort;
    char* reference = edn_write_string(value, &ctx.options, &ctx.size);
    if (!reference) {
        fprintf(stderr, "%s: serialization failed\n", name);
        exit(EXIT_FAILURE);
    }
    ctx.buffer = malloc(ctx.size + 1);
    if (!ctx.buffer || !write_buffer(&ctx) || memcmp(reference, ctx.buffer, ctx.size + 1)) {
        fprintf(stderr, "%s: output mismatch\n", name);
        exit(EXIT_FAILURE);
    }
    free(reference);

    bench_task_t buffer = {&ctx, NULL, write_buffer, NULL, false};
    bench_print_result(name, bench_measure(name, ctx.size, 150, 20, buffer));
    if (!indent && !sort) {
        bench_task_t string = {&ctx, NULL, write_string, free, true};
        bench_print_result("Compact string + free",
                           bench_measure("Compact string + free", ctx.size, 150, 20, string));
    }
    free(ctx.buffer);
}

int main(void) {
    const char* files[] = {"basic_1000.edn", "basic_100000.edn", "ints_1400.edn",
                           "strings_1000.edn", "nested_100000.edn"};
    puts("EDN writer throughput (serialized bytes)");
    bench_print_header();
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        size_t size;
        char* data = bench_read_file(files[i], &size);
        edn_result_t r = edn_read_document(data, size);
        if (r.error != EDN_OK) {
            fprintf(stderr, "%s: %s\n", files[i], r.error_message);
            return EXIT_FAILURE;
        }
        printf("\n--- %s ---\n", files[i]);
        measure(r.value, "Compact buffer", 0, false);
        measure(r.value, "Pretty buffer", 2, false);
        if (edn_type(r.value) == EDN_TYPE_MAP) {
            measure(r.value, "Sorted buffer", 0, true);
        }
        edn_free(r.value);
        free(data);
    }
    return 0;
}
