#include "bench_data.h"
#include "bench_framework.h"
#include "edn.h"

enum { FIRST_BATCH = 16, WARM_BATCH = 256 };

typedef struct {
    const char* data;
    size_t size;
    size_t batch;
    edn_value_t* maps[WARM_BATCH];
    char keys[WARM_BATCH][24];
    edn_value_t* expected[WARM_BATCH];
    edn_value_t* results[WARM_BATCH];
} lookup_t;

static edn_value_t* parse_map(const lookup_t* ctx) {
    edn_result_t r = edn_read(ctx->data, ctx->size);
    if (r.error != EDN_OK) {
        fprintf(stderr, "Map parse failed: %s\n", r.error_message);
        exit(EXIT_FAILURE);
    }
    return r.value;
}

static void prepare_first(void* context) {
    lookup_t* ctx = context;
    for (size_t i = 0; i < ctx->batch; i++) {
        ctx->maps[i] = parse_map(ctx);
        ctx->expected[i] = edn_map_get_value(ctx->maps[i], edn_map_count(ctx->maps[i]) - 1);
    }
}

static void* lookup(void* context) {
    lookup_t* ctx = context;
    for (size_t i = 0; i < ctx->batch; i++) {
        ctx->results[i] = edn_map_get_keyword(ctx->maps[i], ctx->keys[i]);
    }
    return ctx;
}

static void check_results(void* context) {
    lookup_t* ctx = context;
    for (size_t i = 0; i < ctx->batch; i++) {
        if (ctx->results[i] != ctx->expected[i]) {
            fprintf(stderr, "Wrong result for :%s\n", ctx->keys[i]);
            exit(EXIT_FAILURE);
        }
    }
}

static void cleanup_first(void* context) {
    lookup_t* ctx = context;
    check_results(ctx);
    for (size_t i = 0; i < ctx->batch; i++) {
        edn_free(ctx->maps[i]);
    }
}

static void measure(size_t count, const char* name, lookup_t* ctx, bool first) {
    bench_task_t task = {ctx, first ? prepare_first : NULL, lookup,
                         first ? cleanup_first : check_results, false};
    bench_result_t r = bench_measure(name, 0, 150, 20, task);
    printf("%8zu  %-16s %12llu %13.2f\n", count, name,
           (unsigned long long) (r.iterations * ctx->batch),
           (double) r.total_time_ns / r.iterations / ctx->batch);
}

int main(void) {
    const size_t counts[] = {4, 16, 17, 256, 4096};
    puts("edn_map_get_keyword");
    printf("%8s  %-16s %12s %13s\n", "Entries", "Case", "Lookups", "ns/lookup");
    for (size_t n = 0; n < sizeof(counts) / sizeof(counts[0]); n++) {
        size_t count = counts[n];
        lookup_t ctx = {0};
        char* data = bench_make_map(count, &ctx.size);
        ctx.data = data;
        for (size_t i = 0; i < WARM_BATCH; i++) {
            snprintf(ctx.keys[i], sizeof(ctx.keys[i]), "k%06zu", count - 1);
        }
        ctx.batch = FIRST_BATCH;
        measure(count, "first (last key)", &ctx, true);

        edn_value_t* map = parse_map(&ctx);
        ctx.batch = WARM_BATCH;
        for (size_t i = 0; i < WARM_BATCH; i++) {
            ctx.maps[i] = map;
            ctx.expected[i] = edn_map_get_value(map, count - 1);
        }
        measure(count, "warm (last key)", &ctx, false);
        for (size_t i = 0; i < WARM_BATCH; i++) {
            size_t index = (i * 193) % count;
            snprintf(ctx.keys[i], sizeof(ctx.keys[i]), "k%06zu", index);
            ctx.expected[i] = edn_map_get_value(map, index);
        }
        measure(count, "warm (mixed hit)", &ctx, false);
        for (size_t i = 0; i < WARM_BATCH; i++) {
            ctx.keys[i][0] = 'x';
            ctx.expected[i] = NULL;
        }
        measure(count, "warm (miss)", &ctx, false);
        edn_free(map);
        free(data);
    }
    return 0;
}
