/**
 * Benchmark Framework
 * 
 * Timing utilities for EDN benchmarks.
 * 
 * Note: On Unix/macOS/Linux, requires _POSIX_C_SOURCE=200809L for clock_gettime()
 * This is set via -D flag in Makefile for benchmark builds.
 * On Windows, uses QueryPerformanceCounter.
 */

#ifndef BENCH_FRAMEWORK_H
#define BENCH_FRAMEWORK_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
/* Windows timing */
#include <windows.h>

static inline uint64_t bench_get_time_ns(void) {
    LARGE_INTEGER freq, counter;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&counter);
    uint64_t ticks = (uint64_t) counter.QuadPart;
    uint64_t hz = (uint64_t) freq.QuadPart;
    return (ticks / hz) * 1000000000ULL + (ticks % hz) * 1000000000ULL / hz;
}
#else
/* POSIX timing */
#include <time.h>

/* Get current time in nanoseconds */
static inline uint64_t bench_get_time_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000ULL + (uint64_t) ts.tv_nsec;
}
#endif

/* Benchmark result */
typedef struct {
    uint64_t iterations;
    uint64_t total_time_ns;
    double mean_time_us;
    double stddev_time_us;         /* Standard deviation in microseconds */
    double confidence_interval_us; /* 95% confidence interval (±) in microseconds */
    double throughput_gbps;
    size_t data_size;
} bench_result_t;

/* prepare runs outside the timer. run returns the argument for cleanup,
 * or NULL on failure. Only the measured operation contributes to throughput. */
typedef struct {
    void* context;
    void (*prepare)(void*);
    void* (*run)(void*);
    void (*cleanup)(void*);
    bool time_cleanup;
} bench_task_t;

static inline bench_result_t bench_measure(const char* name, size_t size, uint64_t min_duration_ms,
                                           uint64_t min_iterations, bench_task_t task) {
    bench_result_t result = {0};
    result.data_size = size;

    for (int i = 0; i < 3; i++) {
        if (task.prepare) {
            task.prepare(task.context);
        }
        void* closure = task.run(task.context);
        if (!closure) {
            fprintf(stderr, "Warmup failed for %s\n", name);
            exit(EXIT_FAILURE);
        }
        if (task.cleanup) {
            task.cleanup(closure);
        }
    }

    double mean = 0;
    double m2 = 0;
    uint64_t start = bench_get_time_ns();
    do {
        if (task.prepare) {
            task.prepare(task.context);
        }
        uint64_t before = bench_get_time_ns();
        void* closure = task.run(task.context);
        if (!closure) {
            fprintf(stderr, "Benchmark failed for %s\n", name);
            exit(EXIT_FAILURE);
        }
        if (task.cleanup && task.time_cleanup) {
            task.cleanup(closure);
        }
        uint64_t duration = bench_get_time_ns() - before;
        if (task.cleanup && !task.time_cleanup) {
            task.cleanup(closure);
        }

        result.iterations++;
        result.total_time_ns += duration;
        /* Welford's recurrence keeps the variance over the same samples as the mean. */
        double delta = (double) duration - mean;
        mean += delta / result.iterations;
        m2 += delta * ((double) duration - mean);
    } while (bench_get_time_ns() - start < min_duration_ms * 1000000ULL ||
             result.iterations < min_iterations);

    if (result.total_time_ns == 0) {
        fprintf(stderr, "Timer resolution too low for %s\n", name);
        exit(EXIT_FAILURE);
    }
    result.mean_time_us = mean / 1000.0;
    if (result.iterations > 1) {
        result.stddev_time_us = sqrt(m2 / (result.iterations - 1)) / 1000.0;
        result.confidence_interval_us =
            1.96 * result.stddev_time_us / sqrt((double) result.iterations);
    }
    double bytes = (double) result.iterations * size;
    double seconds = (double) result.total_time_ns / 1e9;
    result.throughput_gbps = bytes / seconds / (1024.0 * 1024.0 * 1024.0);
    return result;
}

typedef struct {
    const char* data;
    size_t size;
    void* (*run)(const char*, size_t);
} bench_input_t;

static inline void* bench_run_input(void* context) {
    bench_input_t* input = context;
    return input->run(input->data, input->size);
}

static inline bench_result_t bench_run(const char* name, const char* data, size_t size,
                                       uint64_t min_duration_ms, uint64_t min_iterations,
                                       void* (*run)(const char*, size_t), void (*cleanup)(void*),
                                       int time_cleanup) {
    bench_input_t input = {data, size, run};
    bench_task_t task = {&input, NULL, bench_run_input, cleanup, time_cleanup};
    return bench_measure(name, size, min_duration_ms, min_iterations, task);
}

/**
 * Format number with thousands separator (comma)
 */
static inline void format_with_separator(char* buffer, size_t buffer_size, unsigned long long num) {
    char temp[64];
    snprintf(temp, sizeof(temp), "%llu", num);

    size_t len = strlen(temp);
    size_t commas = (len - 1) / 3;
    size_t total_len = len + commas;

    if (total_len >= buffer_size) {
        snprintf(buffer, buffer_size, "%llu", num);
        return;
    }

    buffer[total_len] = '\0';

    size_t src = len;
    size_t dst = total_len;
    size_t count = 0;

    while (src > 0) {
        if (count == 3) {
            buffer[--dst] = ',';
            count = 0;
        }
        buffer[--dst] = temp[--src];
        count++;
    }
}

/**
 * Print benchmark result
 */
static inline void bench_print_result(const char* name, bench_result_t result) {
    char iterations_str[64];
    format_with_separator(iterations_str, sizeof(iterations_str), result.iterations);

    printf("%-25s ", name);
    printf("%14s  ", iterations_str);
    printf("%10.2f  ", (double) result.total_time_ns / 1000000.0);

    printf("%10.3f ± %-7.3f  ", result.mean_time_us, result.confidence_interval_us);

    printf("%5.3f GiB/s  ", result.throughput_gbps);
    printf("(%zu bytes)\n", result.data_size);
}

/**
 * Print benchmark header
 */
static inline void bench_print_header(void) {
    printf("%-25s %14s  %10s  %21s  %10s  %s\n", "Benchmark", "Iterations", "Total (ms)",
           "Mean (μs)", "Throughput", "Size");
    printf("%-25s %14s  %10s  %20s  %10s  %s\n", "---------", "----------", "----------",
           "---------", "----------", "----");
}

#endif /* BENCH_FRAMEWORK_H */
