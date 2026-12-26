#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

typedef enum { FIRST_FIT, POWER_OF_TWO } Strategy;
typedef struct Allocator Allocator;

/* Область принадлежит вызывающему коду и выровнена по max_align_t. */
Allocator *createMemoryAllocator(void *memory, size_t size, Strategy strategy);
void *alloc(Allocator *pool, size_t size);
/* Допустимы NULL и живые блоки этого же пула. */
void release(Allocator *pool, void *ptr);

#endif
