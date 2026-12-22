#include <stdint.h>
#include <stdlib.h>

#include "edn_internal.h"

static edn_arena_t* init_arena(edn_arena_t* arena, size_t capacity) {
    if (!arena) {
        return NULL;
    }

    arena_block_t* block = (arena_block_t*) (arena + 1);

    block->next = NULL;
    block->used = 0;
    block->capacity = capacity;

    arena->current = block;
    arena->first = block;
    arena->next_block_size = ARENA_MEDIUM_SIZE; /* Grow to medium on next allocation */
    arena->retention_limit = 0;

    return arena;
}

edn_arena_t* edn_arena_create(void) {
    size_t size = sizeof(edn_arena_t) + sizeof(arena_block_t) + ARENA_INITIAL_SIZE;
    return init_arena(malloc(size), ARENA_INITIAL_SIZE);
}

edn_arena_t* edn_arena_from_file(FILE* stream, const char** input, size_t* length) {
    /* No pointers into the first block may escape until the last realloc.
     * The parser can use the space left after the input for its values. */
    const size_t header = sizeof(edn_arena_t) + sizeof(arena_block_t);
    size_t capacity = ARENA_INITIAL_SIZE;
    size_t used = 0;
    edn_arena_t* arena = NULL;
    for (;;) {
        /* Probe one extra byte so an exact fit does not double the allocation. */
        edn_arena_t* next = realloc(arena, header + capacity + 1);
        if (!next) {
            free(arena);
            return NULL;
        }
        arena = next;
        arena_block_t* block = (arena_block_t*) (arena + 1);
        used += fread(block->data + used, 1, capacity + 1 - used, stream);
        if (ferror(stream)) {
            free(arena);
            return NULL;
        }
        if (used <= capacity) {
            break;
        }
        if (capacity > (PTRDIFF_MAX - header - 1) / 2) {
            free(arena);
            return NULL;
        }
        capacity *= 2;
    }

    init_arena(arena, capacity);
    *input = used ? edn_arena_alloc(arena, used) : "";
    *length = used;
    return arena;
}

static void free_blocks(arena_block_t* block) {
    while (block) {
        arena_block_t* next = block->next;
        free(block);
        block = next;
    }
}

void edn_arena_destroy(edn_arena_t* arena) {
    if (arena) {
        free_blocks(arena->first->next);
        free(arena);
    }
}

edn_context_t* edn_context_create(void) {
    edn_context_t* context = malloc(sizeof(*context));
    if (!context) {
        return NULL;
    }
    context->arena = edn_arena_create();
    if (!context->arena) {
        free(context);
        return NULL;
    }
    context->reading = false;
    context->arena->retention_limit = 1024 * 1024;
    return context;
}

void edn_context_destroy(edn_context_t* context) {
    if (context && !context->reading) {
        edn_arena_destroy(context->arena);
        free(context);
    }
}

void edn_context_set_retention_limit(edn_context_t* context, size_t bytes) {
    if (context) {
        context->arena->retention_limit = bytes < ARENA_INITIAL_SIZE ? ARENA_INITIAL_SIZE : bytes;
    }
}

void edn_context_reset(edn_context_t* context) {
    if (!context || context->reading) {
        return;
    }
    edn_arena_t* arena = context->arena;
    arena->current = arena->first;
    arena->first->used = 0;
    arena->next_block_size = ARENA_MEDIUM_SIZE;
    size_t remaining = arena->retention_limit - ARENA_INITIAL_SIZE;
    arena_block_t* block = arena->first;
    while (block->next && block->next->capacity <= remaining) {
        block = block->next;
        remaining -= block->capacity;
        block->used = 0;
    }
    free_blocks(block->next);
    block->next = NULL;
}

static void* edn_arena_alloc_slow(edn_arena_t* arena, size_t size) {
    arena_block_t* block = arena->current;
    /* After reset, every block past current is unused by this parse. */
    while (block->next && block->next->capacity < size) {
        arena_block_t* unused = block->next;
        block->next = unused->next;
        free(unused);
    }
    if (!block->next) {
        size_t capacity = size > arena->next_block_size ? size : arena->next_block_size;
        arena_block_t* next = malloc(sizeof(*next) + capacity);
        if (!next) {
            return NULL;
        }
        next->next = NULL;
        next->capacity = capacity;
        block->next = next;
    }
    block = block->next;
    arena->current = block;

    /* Adaptive growth: double size up to LARGE limit */
    if (arena->next_block_size < ARENA_LARGE_SIZE) {
        arena->next_block_size *= 2;
        if (arena->next_block_size > ARENA_LARGE_SIZE) {
            arena->next_block_size = ARENA_LARGE_SIZE;
        }
    }

    block->used = size;
    return block->data;
}

void* edn_arena_alloc(edn_arena_t* arena, size_t size) {
    if (!arena) {
        return NULL;
    }

    /* Round up to 8-byte alignment, guarding against size_t overflow. */
    if (size > SIZE_MAX - 7) {
        return NULL;
    }
    size = (size + 7) & ~(size_t) 7;

    /* Refuse single allocations larger than the largest planned block, to
     * defend against unchecked size arithmetic propagating into malloc. */
    if (size > SIZE_MAX - sizeof(arena_block_t)) {
        return NULL;
    }

    arena_block_t* block = arena->current;

    if (size <= block->capacity - block->used) {
        void* ptr = block->data + block->used;
        block->used += size;
        return ptr;
    }

    return edn_arena_alloc_slow(arena, size);
}
