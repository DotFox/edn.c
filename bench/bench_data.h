#ifndef BENCH_DATA_H
#define BENCH_DATA_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static inline char* bench_read_file(const char* filename, size_t* size) {
    char path[256];
    snprintf(path, sizeof(path), "bench/data/%s", filename);
    FILE* file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END) != 0) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    long length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Invalid benchmark file: %s\n", path);
        exit(EXIT_FAILURE);
    }
    char* data = malloc((size_t) length + 1);
    if (!data || fread(data, 1, (size_t) length, file) != (size_t) length) {
        fprintf(stderr, "Could not read %s\n", path);
        exit(EXIT_FAILURE);
    }
    fclose(file);
    data[length] = '\0';
    *size = (size_t) length;
    return data;
}

static inline char* bench_make_map(size_t count, size_t* size) {
    if (count > (SIZE_MAX - 3) / 32) {
        exit(EXIT_FAILURE);
    }
    size_t capacity = count * 32 + 3;
    char* data = malloc(capacity);
    if (!data) {
        exit(EXIT_FAILURE);
    }
    size_t used = 0;
    data[used++] = '{';
    for (size_t i = 0; i < count; i++) {
        int n = snprintf(data + used, capacity - used, ":k%06zu %zu ", i, i);
        if (n < 0 || (size_t) n >= capacity - used - 1) {
            exit(EXIT_FAILURE);
        }
        used += (size_t) n;
    }
    data[used++] = '}';
    data[used] = '\0';
    *size = used;
    return data;
}

#endif
