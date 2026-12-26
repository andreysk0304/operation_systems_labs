#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "allocator.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

enum { POOL = 1 << 20, N = 2048, RUNS = 31 };
static size_t sizes[N], order[N];
static void *blocks[N];

static uint32_t state = 13;
static uint32_t random_value(void) {
    state = state * 1664525u + 1013904223u;
    return state;
}

static uint64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int compare(const void *x, const void *y) {
    uint64_t a = *(const uint64_t *)x, b = *(const uint64_t *)y;
    return (a > b) - (a < b);
}

static void prepare(int scenario) {
    state = 13;
    for (size_t i = 0; i < N; ++i) {
        sizes[i] = scenario == 0 ? 32 : scenario == 1 ? 113 : 1 + random_value() % 240;
        order[i] = i;
    }
    for (size_t i = N - 1; i > 0; --i) {
        size_t j = random_value() % (i + 1);
        size_t tmp = order[j];
        order[j] = order[i];
        order[i] = tmp;
    }
}

static int measure(void *memory, Strategy strategy, const char *name) {
    uint64_t allocation[RUNS], freeing[RUNS], reuse[RUNS];
    for (int r = -1; r < RUNS; ++r) {
        Allocator *pool = createMemoryAllocator(memory, POOL, strategy);
        if (!pool) return 1;
        uint64_t a = now();
        for (size_t i = 0; i < N; ++i) blocks[i] = alloc(pool, sizes[i]);
        uint64_t b = now();
        for (size_t i = 0; i < N; ++i) if (!blocks[i]) return 1;
        uint64_t c = now();
        for (size_t i = 0; i < N; ++i) release(pool, blocks[order[i]]);
        uint64_t d = now();
        for (size_t i = 0; i < N; ++i) blocks[i] = alloc(pool, sizes[i]);
        uint64_t e = now();
        for (size_t i = 0; i < N; ++i) if (!blocks[i]) return 1;
        if (r >= 0) {
            allocation[r] = b - a;
            freeing[r] = d - c;
            reuse[r] = e - d;
        }
    }
    qsort(allocation, RUNS, sizeof(uint64_t), compare);
    qsort(freeing, RUNS, sizeof(uint64_t), compare);
    qsort(reuse, RUNS, sizeof(uint64_t), compare);

    Allocator *pool = createMemoryAllocator(memory, POOL, strategy);
    size_t count = 0, bytes = 0;
    while (alloc(pool, sizes[count % N])) {
        bytes += sizes[count % N];
        ++count;
    }
    printf("%s,%s,%zu,%zu,%.2f,%.2f,%.2f,%.2f\n", name,
           strategy == FIRST_FIT ? "first" : "pow2", count, bytes, 100.0 * bytes / POOL,
           allocation[RUNS/2] / (double)N, freeing[RUNS/2] / (double)N, reuse[RUNS/2] / (double)N);
    return 0;
}

int main(void) {
    void *memory = mmap(NULL, POOL, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    memset(memory, 0, POOL);
    const char *names[] = {"32", "113", "mixed"};
    puts("size,method,blocks,payload,usage_pct,alloc_ns,free_ns,reuse_ns");
    int error = 0;
    for (int i = 0; i < 3 && !error; ++i) {
        prepare(i);
        error = measure(memory, FIRST_FIT, names[i]) || measure(memory, POWER_OF_TWO, names[i]);
    }
    if (error) fputs("Недостаточно памяти для серии\n", stderr);
    if (munmap(memory, POOL)) {
        perror("munmap");
        return 1;
    }
    return error;
}
