/**
 * Integration benchmarks using real EDN data files
 * 
 * Benchmarks the complete parsing pipeline with realistic workloads.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/edn.h"
#include "bench_data.h"
#include "bench_framework.h"

static void* bench_parse_only(const char* data, size_t size) {
    return edn_read(data, size).value;
}

static void bench_free_value(void* closure) {
    edn_free(closure);
}

static void bench_file(const char* filename, const char* description, bool include_free) {
    size_t size;
    char* data = bench_read_file(filename, &size);
    bench_result_t result = bench_run(description, data, size, 500, 1000, bench_parse_only,
                                      bench_free_value, include_free);
    bench_print_result(description, result);
    free(data);
}

int main(void) {
    printf("EDN.C Integration Benchmarks\n");
    printf("============================\n\n");

    printf("=== PARSE-ONLY MODE (Pure Parsing Performance) ===\n");
    printf("Measures only parsing time, excludes memory cleanup\n\n");
    bench_print_header();

    /* Basic maps with increasing size */
    printf("\n--- Basic Maps ---\n");
    bench_file("basic_10.edn", "basic_10 (9 bytes)", 0);
    bench_file("basic_100.edn", "basic_100 (97 bytes)", 0);
    bench_file("basic_1000.edn", "basic_1000 (898 bytes)", 0);
    bench_file("basic_10000.edn", "basic_10000 (10 KB)", 0);
    bench_file("basic_100000.edn", "basic_100000 (99 KB)", 0);

    /* Keywords */
    printf("\n--- Keyword Vectors ---\n");
    bench_file("keywords_10.edn", "keywords_10 (116 bytes)", 0);
    bench_file("keywords_100.edn", "keywords_100 (886 bytes)", 0);
    bench_file("keywords_1000.edn", "keywords_1000 (9.7 KB)", 0);
    bench_file("keywords_10000.edn", "keywords_10000 (117 KB)", 0);

    /* Integers */
    printf("\n--- Integer Arrays ---\n");
    bench_file("ints_1400.edn", "ints_1400 (10 KB)", 0);

    /* Strings */
    printf("\n--- String Collections ---\n");
    bench_file("strings_1000.edn", "strings_1000 (55 KB)", 0);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    /* Uses \uXXXX string escapes, which the reader only accepts with the Clojure extension */
    bench_file("strings_uni_250.edn", "strings_uni_250 (56 KB)", 0);
#endif

    /* Deeply nested */
    printf("\n--- Nested Structures ---\n");
    bench_file("nested_100000.edn", "nested_100000 (96 KB)", 0);

    printf("\n\n=== ROUNDTRIP MODE (Parse + Free) ===\n");
    printf("Measures complete roundtrip including memory cleanup\n\n");
    bench_print_header();

    /* Basic maps with increasing size */
    printf("\n--- Basic Maps ---\n");
    bench_file("basic_10.edn", "basic_10 (9 bytes)", 1);
    bench_file("basic_100.edn", "basic_100 (97 bytes)", 1);
    bench_file("basic_1000.edn", "basic_1000 (898 bytes)", 1);
    bench_file("basic_10000.edn", "basic_10000 (10 KB)", 1);
    bench_file("basic_100000.edn", "basic_100000 (99 KB)", 1);

    /* Keywords */
    printf("\n--- Keyword Vectors ---\n");
    bench_file("keywords_10.edn", "keywords_10 (116 bytes)", 1);
    bench_file("keywords_100.edn", "keywords_100 (886 bytes)", 1);
    bench_file("keywords_1000.edn", "keywords_1000 (9.7 KB)", 1);
    bench_file("keywords_10000.edn", "keywords_10000 (117 KB)", 1);

    /* Integers */
    printf("\n--- Integer Arrays ---\n");
    bench_file("ints_1400.edn", "ints_1400 (10 KB)", 1);

    /* Strings */
    printf("\n--- String Collections ---\n");
    bench_file("strings_1000.edn", "strings_1000 (55 KB)", 1);
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    bench_file("strings_uni_250.edn", "strings_uni_250 (56 KB)", 1);
#endif

    /* Deeply nested */
    printf("\n--- Nested Structures ---\n");
    bench_file("nested_100000.edn", "nested_100000 (96 KB)", 1);

    printf("\n");
    printf("Notes:\n");
    printf("  - Parse-only: Measures pure parsing performance (cleanup deferred)\n");
    printf("  - Roundtrip: Includes both parsing and memory cleanup\n");
    printf("  - Each benchmark runs for at least 500ms and 1000 iterations\n");
    printf("  - Warmup: 3 iterations before measurement\n");
    printf("  - GiB/s calculated as: (iterations × file_size) / time / 1024³\n");

    return 0;
}
