#include "bench_data.h"
#include "bench_framework.h"
#include "edn.h"

typedef struct {
    edn_context_t* reader;
    const char* data;
    size_t size;
} input_t;

static void* read_once(void* context) {
    input_t* input = context;
    return edn_read(input->data, input->size).value;
}

static void release(void* value) {
    edn_free(value);
}

static void* read_reused(void* context) {
    input_t* input = context;
    return edn_context_read(input->reader, input->data, input->size, NULL).value;
}

int main(void) {
    const char* files[] = {"basic_10.edn",  "basic_1000.edn",     "basic_100000.edn",
                           "ints_1400.edn", "keywords_10000.edn", "strings_1000.edn"};
    puts("Repeated reads (context creation and destruction excluded)");
    bench_print_header();
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        size_t size;
        char* data = bench_read_file(files[i], &size);
        input_t input = {NULL, data, size};
        printf("\n--- %s ---\n", files[i]);
        bench_task_t once = {&input, NULL, read_once, release, true};
        bench_print_result("Read + free", bench_measure(files[i], size, 250, 100, once));
        input.reader = edn_context_create();
        if (!input.reader) {
            return EXIT_FAILURE;
        }
        bench_task_t reused = {&input, NULL, read_reused, NULL, false};
        bench_print_result("Reset + read", bench_measure(files[i], size, 250, 100, reused));
        edn_context_destroy(input.reader);
        free(data);
    }
    return 0;
}
