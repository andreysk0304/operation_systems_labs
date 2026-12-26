#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include "allocator.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

enum { SIZE = 65536, SLOTS = 128 };

static void check(void *memory, Strategy strategy) {
    Allocator *a = createMemoryAllocator(memory, SIZE, strategy);
    assert(a && !alloc(a, 0) && !alloc(a, SIZE_MAX) && !alloc(a, SIZE_MAX / 2));
    release(a, NULL);
    unsigned char *p[SLOTS] = {0};
    size_t lengths[SLOTS] = {0};
    uint32_t seed = 13;
    for (int step = 0; step < 20000; ++step) {
        seed = 1664525u * seed + 1013904223u;
        unsigned i = (seed >> 16) % SLOTS;
        if (p[i]) {
            for (size_t j = 0; j < lengths[i]; ++j) assert(p[i][j] == i + 1);
            release(a, p[i]);
            p[i] = NULL;
        } else {
            lengths[i] = 1 + seed % 512;
            p[i] = alloc(a, lengths[i]);
            if (!p[i]) continue;
            assert((uintptr_t)p[i] % _Alignof(max_align_t) == 0);
            assert(p[i] >= (unsigned char *)memory &&
                   p[i] <= (unsigned char *)memory + SIZE - lengths[i]);
            for (unsigned k = 0; k < SLOTS; ++k)
                if (k != i && p[k])
                    assert(p[i] + lengths[i] <= p[k] || p[k] + lengths[k] <= p[i]);
            memset(p[i], i + 1, lengths[i]);
        }
    }
    for (unsigned i = 0; i < SLOTS; ++i) release(a, p[i]);
    if (strategy == FIRST_FIT) assert(alloc(a, SIZE - 1024));

    a = createMemoryAllocator(memory, SIZE, strategy);
    void *first = alloc(a, 100);
    assert(first);
    while (alloc(a, 100)) {}
    release(a, first);
    assert(alloc(a, 100) == first);
}

int main(void) {
    void *memory = mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(memory != MAP_FAILED);
    assert(!createMemoryAllocator(NULL, SIZE, FIRST_FIT));
    assert(!createMemoryAllocator(memory, 1, POWER_OF_TWO));
    assert(!createMemoryAllocator((char *)memory + 1, SIZE - 1, FIRST_FIT));
    check(memory, FIRST_FIT);
    check(memory, POWER_OF_TWO);
    assert(munmap(memory, SIZE) == 0);
    puts("OK");
}
