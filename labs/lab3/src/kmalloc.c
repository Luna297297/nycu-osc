#include <stdint.h>
#include "buddy.h"
#include "kmalloc.h"
#include "uart.h"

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

static int refill_pool(struct chunk_pool *pool) {
    void *page_mem = alloc_pages(0);
    if (page_mem == NULL) return -1;

    int pool_id = pool - pools;

    if (buddy_set_pool(page_mem, pool_id) != 0) {
        free_pages(page_mem);
        return -1;
    }

    unsigned char *page_start = page_mem;
    size_t single_chunk_size = pool->chunk_size;
    size_t chunk_cnt = 4096 / pool->chunk_size;
    for (size_t chunk_idx = 0; chunk_idx < chunk_cnt; chunk_idx++) {
        struct free_chunk *chunk = (struct free_chunk *)(page_start + chunk_idx * single_chunk_size);

        chunk->next = pool->head;
        pool->head = chunk;
    }

    return 0;
}

void kmalloc_init(void) {
    for (int i = 0; i < 8; i++) {
        pools[i].chunk_size = 16 << i;
        pools[i].head = NULL;
    }
}

void *kmalloc(size_t size) {
    if (size == 0) return NULL;
    if (size > 2048) return buddy_alloc(size);

    struct chunk_pool *pool = required_pool(size);
    if (pool == NULL) return NULL;

    if (pool->head == NULL) {
        if (refill_pool(pool) != 0) return NULL;
    }
    struct free_chunk *chunk = pool->head;
    pool->head = chunk->next;

    uart_puts("[Chunk alloc] address ");
    uart_hex((unsigned long)chunk);
    uart_puts(", pool ");
    uart_hex((unsigned long)(pool - pools));
    uart_puts(", requested bytes ");
    uart_hex((unsigned long)size);
    uart_puts(", chunk bytes ");
    uart_hex((unsigned long)pool->chunk_size);
    uart_puts("\n");

    return chunk;
}

void kfree(void *ptr) {
    if (ptr == NULL) return;

    uintptr_t addr = (uintptr_t)ptr;
    uintptr_t page_addr = addr - (addr % 4096UL);

    int pool_id = buddy_get_pool((void *)page_addr);
    if (pool_id == -2) return;
    if (pool_id == -1) {
        free_pages(ptr);
        return;
    }

    size_t offset = addr - page_addr;
    if (offset % pools[pool_id].chunk_size != 0) return;

    struct free_chunk *chunk = ptr;

    chunk->next = pools[pool_id].head;
    pools[pool_id].head = chunk;

    uart_puts("[Chunk free] address ");
    uart_hex((unsigned long)ptr);
    uart_puts(", pool ");
    uart_hex((unsigned long)pool_id);
    uart_puts(", chunk bytes ");
    uart_hex((unsigned long)pools[pool_id].chunk_size);
    uart_puts("\n");

    return;
}
