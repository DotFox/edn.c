#ifndef BENCH_ALLOC_H
#define BENCH_ALLOC_H

#include <stdlib.h>

void* bench_malloc(size_t size);
void* bench_calloc(size_t count, size_t size);
void* bench_realloc(void* ptr, size_t size);
void bench_free(void* ptr);

#define malloc bench_malloc
#define calloc bench_calloc
#define realloc bench_realloc
#define free bench_free

#endif
