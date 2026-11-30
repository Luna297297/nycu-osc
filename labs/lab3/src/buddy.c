#include <stddef.h> 
#include <stdint.h>

#include "buddy.h"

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
    }

    for (int i = 0; i < FRAME_COUNT; i+= (1UL << MAX_ORDER)) {
        frames[i].order = MAX_ORDER;
        free_list_add(MAX_ORDER, &frames[i]);
    }

}
void *alloc_pages(unsigned int order) {
    (void)order;
    return 0;
}
void free_pages(void *ptr) {}