#include <stddef.h>
#include <stdint.h>

#include "buddy.h"
#include "uart.h"

#define PAGE_SIZE    4096UL
#define MAX_ORDER    10
#define ARENA_START  0x84000000UL
#define ARENA_END    0x85000000UL
#define FRAME_COUNT ((ARENA_END - ARENA_START) / PAGE_SIZE)

struct page {
    int order;
    int refcount;
    struct page *prev;
    struct page *next;
    int pool_id;
};

static struct page frames[FRAME_COUNT];
static struct page *free_area[MAX_ORDER + 1];

static void *frame_to_ptr(size_t idx) {
    if (idx >= FRAME_COUNT) return NULL;
    uintptr_t addr = ARENA_START + idx * PAGE_SIZE;

    return (void *)addr;
}

static struct page *ptr_to_frame(void *ptr) {
    uintptr_t addr = (uintptr_t)ptr;
    if (addr < ARENA_START || addr >= ARENA_END) return NULL;

    size_t offset = addr - ARENA_START;
    if (offset % PAGE_SIZE != 0) return NULL;

    size_t idx = offset / PAGE_SIZE;

    return &frames[idx];
}

static void free_list_add(unsigned int order, struct page *block) {
    block->prev = NULL;
    block->next = free_area[order];

    if (free_area[order] != NULL) {
        block->next->prev = block;
    }

    free_area[order] = block;
}

static void free_list_remove(unsigned int order, struct page *block) {
    if (block->prev != NULL) {
        block->prev->next = block->next;
    } else {
        free_area[order] = block->next;
    }

    if (block->next != NULL) {
        block->next->prev = block->prev;
    }

    block->prev = NULL;
    block->next = NULL;
}

static struct page* get_buddy(struct page* block, unsigned int order) {
    size_t idx = block - &frames[0];
    size_t buddy_idx = idx ^ (1UL << order);

    if (buddy_idx >= FRAME_COUNT) return NULL;

    return &frames[buddy_idx];
}

void buddy_init(void) {
    for (int i = 0; i <= MAX_ORDER; i++) {
        free_area[i] = NULL;
    }

    for(int i = 0; i < FRAME_COUNT; i++) {
        struct page* curr = &frames[i];

        curr->order = -1;
        curr->refcount = 0;
        curr->prev = NULL;
        curr->next = NULL;
        curr->pool_id = -1;
    }

    for (int i = 0; i < FRAME_COUNT; i+= (1UL << MAX_ORDER)) {
        frames[i].order = MAX_ORDER;
        free_list_add(MAX_ORDER, &frames[i]);
    }

    /* Temporary initialization check: read the list without changing it. */
    struct page *node = free_area[MAX_ORDER];
    size_t count = 0;

    uart_puts("[Buddy init] order: ");
    uart_hex(MAX_ORDER);
    uart_puts("\n");

    while (node != NULL) {
        uart_puts("  free block start index: ");
        uart_hex((unsigned long)(node - frames));
        uart_puts("\n");
        count++;
        node = node->next;
    }

    uart_puts("[Buddy init] block count: ");
    uart_hex((unsigned long)count);
    uart_puts("\n");
}
void *alloc_pages(unsigned int order) {
    if (order > MAX_ORDER) return NULL;
    unsigned int curr_order = order;

    while (curr_order <= MAX_ORDER && free_area[curr_order] == NULL) {
        curr_order++;
    }

    if (curr_order > MAX_ORDER) return NULL;

    struct page* block = free_area[curr_order];
    free_list_remove(curr_order, block);

    while (curr_order > order) {
        curr_order--;

        struct page* buddy = get_buddy(block, curr_order);

        uart_puts("[Split] order ");
        uart_hex(curr_order + 1);
        uart_puts(" -> ");
        uart_hex(curr_order);
        uart_puts(", left index ");
        uart_hex((unsigned long)(block - frames));
        uart_puts(", right index ");
        uart_hex((unsigned long)(buddy - frames));
        uart_puts("\n");

        buddy->order = curr_order;
        buddy->refcount = 0;

        free_list_add(curr_order, buddy);
    }
    block->order = order;
    block->refcount = 1;

    size_t idx = block - frames;
    void *addr = frame_to_ptr(idx);

    uart_puts("[Alloc] address ");
    uart_hex((unsigned long)addr);
    uart_puts(", order ");
    uart_hex(block->order);
    uart_puts(", index ");
    uart_hex((unsigned long)idx);
    uart_puts("\n");

    return addr;
}

void *buddy_alloc(size_t size) {
    if (size == 0 || size > PAGE_SIZE << MAX_ORDER) return NULL;

    unsigned int order = 0;

    while (order <= MAX_ORDER) {
        if (size <= PAGE_SIZE << order) break;
        else order++;
    }

    return alloc_pages(order);
}


void free_pages(void *ptr) {
    struct page *block = ptr_to_frame(ptr);

    if (block == NULL) return;
    if (block->order < 0 || block->order > MAX_ORDER) return;
    if (block->refcount != 1) return;

    uart_puts("[Free] address ");
    uart_hex((unsigned long)ptr);
    uart_puts(", order ");
    uart_hex(block->order);
    uart_puts(", index ");
    uart_hex((unsigned long)(block - frames));
    uart_puts("\n");

    block->refcount = 0;
    int order = block->order;

    while (order < MAX_ORDER) {
        struct page* buddy = get_buddy(block, order);

        if (buddy == NULL) break;
        if (buddy->refcount != 0 || buddy->order != order) break;

        free_list_remove(order, buddy);

        if (buddy < block) {
            struct page* temp = block;
            block = buddy;
            buddy = temp;
        }

        buddy->order = -1;

        order++;

        uart_puts("[Merge] order ");
        uart_hex(order - 1);
        uart_puts(" -> ");
        uart_hex(order);
        uart_puts(", left index ");
        uart_hex((unsigned long)(block - frames));
        uart_puts(", right index ");
        uart_hex((unsigned long)(buddy - frames));
        uart_puts("\n");

        block->order = order;
        block->refcount = 0;
    }

    free_list_add(order,block);
}

int buddy_set_pool(void *page_ptr, int pool_id) {
    struct page *frame_meta = ptr_to_frame(page_ptr); //指向 &Frame[i]

    if (frame_meta == NULL) return -1;
    if (frame_meta->order != 0 || frame_meta->refcount != 1) return -1;
    if (pool_id < 0 || pool_id > 7) return -1;

    frame_meta->pool_id = pool_id;

    return 0;
}

int buddy_get_pool(void *page_ptr) {
    struct page *frame_meta = ptr_to_frame(page_ptr);
    if (frame_meta == NULL) return -2;

    // allocation state check
    int order = frame_meta->order;
    if (order < 0 || order > MAX_ORDER || frame_meta->refcount != 1) return -2;

    // id check
    int id = frame_meta->pool_id;
    if (id == -1) return -1;
    if (id >= 0 && id <= 7 && order == 0) return id;

    return -2;
}
