#include <string.h>

#include "bench_data.h"
#include "bench_framework.h"
#include "edn.h"

typedef struct {
    const char* data;
    size_t size, chunk_size, events;
    edn_reader_action_t action;
    bool found;
} stream_input_t;

static bool is_marker(const edn_value_t* value) {
    int64_t number;
    return edn_int64_get(value, &number) && number == 42;
}

static void* build_tree(void* context) {
    stream_input_t* input = context;
    edn_result_t result = edn_read_document(input->data, input->size);
    bool ok = !result.error && edn_vector_count(result.value) == 2 &&
              is_marker(edn_vector_get(result.value, 1));
    edn_free(result.value);
    return ok ? context : NULL;
}

static edn_reader_action_t visit(const edn_event_t* event, void* context) {
    stream_input_t* input = context;
    input->events++;
    if (event->kind == EDN_EVENT_BEGIN && !event->depth)
        return input->action;
    if (event->kind == EDN_EVENT_VALUE && event->depth == 1) {
        input->found = is_marker(event->value);
    }
    return EDN_READER_CONTINUE;
}

static void* read_stream(void* context) {
    stream_input_t* input = context;
    input->found = false;
    input->events = 0;
    edn_reader_t* reader = edn_reader_create(visit, input, 0);
    if (!reader)
        return NULL;
    for (size_t i = 0; i < input->size; i += input->chunk_size) {
        size_t n = input->size - i;
        if (n > input->chunk_size)
            n = input->chunk_size;
        if (edn_reader_feed(reader, input->data + i, n).error) {
            edn_reader_destroy(reader);
            return NULL;
        }
    }
    bool ok = !edn_reader_finish(reader).error && input->found &&
              (input->action == EDN_READER_SKIP_NEXT ? input->events == 3 : input->events > 3);
    edn_reader_destroy(reader);
    return ok ? context : NULL;
}

static void measure_stream(const char* label, const char* payload, size_t size) {
    char* data = malloc(size + 6);
    if (!data)
        exit(EXIT_FAILURE);
    data[0] = '[';
    memcpy(data + 1, payload, size);
    memcpy(data + 1 + size, " 42]", 5);
    stream_input_t input = {.data = data, .size = size + 5, .chunk_size = size + 5};
    bench_task_t tree = {&input, NULL, build_tree, NULL, false};
    bench_task_t events = {&input, NULL, read_stream, NULL, false};
    printf("\n--- %s ---\n", label);
    bench_print_result("Build tree + free", bench_measure(label, input.size, 250, 100, tree));
    bench_print_result("All events, one buffer",
                       bench_measure(label, input.size, 250, 100, events));
    size_t count = input.events;
    input.chunk_size = 4096;
    bench_print_result("All events, 4 KiB", bench_measure(label, input.size, 250, 100, events));
    if (count != input.events) {
        fprintf(stderr, "%s: event counts differ between chunk sizes\n", label);
        exit(EXIT_FAILURE);
    }
    input.action = EDN_READER_SKIP_NEXT;
    bench_print_result("Skip first form, 4 KiB",
                       bench_measure(label, input.size, 250, 100, events));
    free(data);
}

int main(void) {
    const char* files[] = {"basic_100000.edn", "ints_1400.edn", "keywords_10000.edn",
                           "strings_1000.edn", "nested_100000.edn"};
    puts("Tree construction and event delivery, including creation and destruction");
    bench_print_header();
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        size_t size;
        char* data = bench_read_file(files[i], &size);
        measure_stream(files[i], data, size);
        free(data);
    }
    size_t size = 1024 * 1024;
    char* string = malloc(size);
    if (!string)
        return EXIT_FAILURE;
    memset(string, 'x', size);
    string[0] = string[size - 1] = '"';
    measure_stream("1 MiB string", string, size);
    free(string);
    return 0;
}
