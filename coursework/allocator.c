#include "allocator.h"
#include <limits.h>
#include <stdint.h>

typedef union Block Block;
union Block {
    struct {
        size_t size;
        Block *next;
    };
    max_align_t alignment;
};

enum { BINS = sizeof(size_t) * CHAR_BIT };

struct Allocator {
    Strategy strategy;
    unsigned char *cursor;
    size_t left;
    Block *heads[BINS];
};

#define ALIGNMENT _Alignof(max_align_t)

Allocator *createMemoryAllocator(void *memory, size_t size, Strategy strategy) {
    const size_t offset = (sizeof(Allocator) + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
    if (!memory || (uintptr_t)memory % ALIGNMENT || size < offset + sizeof(Block) + ALIGNMENT ||
        (strategy != FIRST_FIT && strategy != POWER_OF_TWO)) return NULL;

    Allocator *pool = memory;
    *pool = (Allocator){.strategy = strategy, .cursor = (unsigned char *)memory + offset,
                        .left = size - offset};
    if (strategy == FIRST_FIT) {
        Block *first = (Block *)pool->cursor;
        first->size = pool->left;
        first->next = NULL;
        pool->heads[0] = first;
    }
    return pool;
}

static Block *first_fit(Allocator *pool, size_t need) {
    Block **link = &pool->heads[0];
    while (*link && (*link)->size < need) link = &(*link)->next;
    Block *block = *link;
    if (!block) return NULL;

    if (block->size - need >= sizeof(Block) + ALIGNMENT) {
        Block *tail = (Block *)((unsigned char *)block + need);
        tail->size = block->size - need;
        tail->next = block->next;
        block->size = need;
        *link = tail;
    } else {
        *link = block->next;
    }
    return block;
}

static Block *power_of_two(Allocator *pool, size_t need) {
    size_t capacity = 1;
    unsigned bin = 0;
    while (capacity < need) {
        if (capacity > SIZE_MAX / 2) return NULL;
        capacity *= 2;
        ++bin;
    }
    Block *block = pool->heads[bin];
    if (block) {
        pool->heads[bin] = block->next;
    } else {
        if (capacity > pool->left) return NULL;
        block = (Block *)pool->cursor;
        pool->cursor += capacity;
        pool->left -= capacity;
    }
    block->size = bin;
    return block;
}

void *alloc(Allocator *pool, size_t size) {
    if (!pool || !size || size > SIZE_MAX - sizeof(Block) - (ALIGNMENT - 1)) return NULL;
    size_t need = sizeof(Block) + (size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
    Block *b = pool->strategy == FIRST_FIT ? first_fit(pool, need) : power_of_two(pool, need);
    return b ? b + 1 : NULL;
}

static void merge_right(Block *block) {
    Block *next = block->next;
    if (next && (unsigned char *)block + block->size == (unsigned char *)next) {
        block->size += next->size;
        block->next = next->next;
    }
}

void release(Allocator *pool, void *ptr) {
    if (!pool || !ptr) return;
    Block *block = (Block *)ptr - 1;
    if (pool->strategy == POWER_OF_TWO) {
        size_t bin = block->size;
        block->next = pool->heads[bin];
        pool->heads[bin] = block;
        return;
    }

    Block *prev = NULL;
    Block **link = &pool->heads[0];
    while (*link && (uintptr_t)*link < (uintptr_t)block) {
        prev = *link;
        link = &prev->next;
    }
    block->next = *link;
    *link = block;
    merge_right(block);
    if (prev) merge_right(prev);
}
