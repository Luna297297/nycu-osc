#include <stddef.h>
#include "kmalloc.h"


struct free_chunk {
    struct free_chunk *next;
};

struct chunk_pool {
    size_t chunk_size;
    struct free_chunk *head;
};

static struct chunk_pool pools[8];
static struct chunk_pool *required_pool(size_t required) {
    if (required == 0 || required > 2048) return NULL;
    for (int i = 0; i < 8; i++) {
        if (pools[i].chunk_size >= required) {
            return &pools[i];
        }
    }
    return NULL;
}

void kmalloc_init(void) {
    for (int i = 0; i < 8; i++) {
        pools[i].chunk_size = 16 << i;
        pools[i].head = NULL;
    }
}
