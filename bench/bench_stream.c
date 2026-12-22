#include <string.h>

#include "bench_data.h"
#include "bench_framework.h"
#include "edn.h"

typedef struct {
    const char* data;
    size_t size;
    edn_reader_action_t action;
    bool found;
} stream_input_t;

static edn_reader_action_t visit(const edn_event_t* event, void* context) {
    stream_input_t* input = context;
    if (event->kind == EDN_EVENT_BEGIN && !event->depth)
        return input->action;
    if (event->kind == EDN_EVENT_VALUE && event->depth == 1) {
        int64_t number;
        input->found = edn_int64_get(event->value, &number) && number == 42;
    }
    return EDN_READER_CONTINUE;
}

static void* read_stream(void* context) {
    stream_input_t* input = context;
    input->found = false;
    edn_reader_t* reader = edn_reader_create(visit, input, 0);
    if (!reader)
        return NULL;
    for (size_t i = 0; i < input->size; i += 4096) {
        size_t n = input->size - i;
        if (edn_reader_feed(reader, input->data + i, n < 4096 ? n : 4096).error) {
            edn_reader_destroy(reader);
            return NULL;
        }
    }
    bool ok = !edn_reader_finish(reader).error && input->found;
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
    stream_input_t input = {data, size + 5, EDN_READER_CONTINUE, false};
    bench_task_t task = {&input, NULL, read_stream, NULL, false};
    printf("\n--- %s ---\n", label);
    bench_print_result("All events", bench_measure(label, input.size, 250, 100, task));
    input.action = EDN_READER_SKIP_NEXT;
    bench_print_result("Skip first form", bench_measure(label, input.size, 250, 100, task));
    free(data);
}

int main(void) {
    const char* files[] = {"basic_100000.edn", "ints_1400.edn", "nested_100000.edn"};
    puts("Incremental reader, 4096-byte chunks, including creation and destruction");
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
