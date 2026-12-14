#include <stddef.h>
#include <stdint.h>

#include "buddy.h"
#include "memory.h"
#include "uart.h"

#define MAX_ORDER    10
#define MAX_FRAMES   ((2UL << 30) / PAGE_SIZE)

struct page {
    int order;
    int refcount;
    struct page *prev;
    struct page *next;
    int pool_id;
};

static struct page frames[MAX_FRAMES];
static uintptr_t arena_start;
static uintptr_t arena_end;
static size_t frame_count;
static int lists_ready;
static int allocator_ready;
static int allocations_started;
static struct page *free_area[MAX_ORDER + 1];

static void *frame_to_ptr(size_t idx) {
    if (idx >= frame_count) return NULL;
    uintptr_t addr = arena_start + idx * PAGE_SIZE;

    return (void *)addr;
}

static struct page *ptr_to_frame(void *ptr) {
    if (!allocator_ready) return NULL;
    uintptr_t addr = (uintptr_t)ptr;
    if (addr < arena_start || addr >= arena_end) return NULL;

    size_t offset = addr - arena_start;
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

    if (buddy_idx >= frame_count) return NULL;

    return &frames[buddy_idx];
}

int buddy_init(uintptr_t base, size_t size) {
    allocator_ready = 0;
    lists_ready = 0;
    allocations_started = 0;
    if (size == 0 || size > UINTPTR_MAX - base) return -1;

    uintptr_t end = base + size;
    size_t padding = (PAGE_SIZE - base % PAGE_SIZE) % PAGE_SIZE;
    if (padding > size) return -1;
    base += padding;
    end -= end % PAGE_SIZE;
    if (base >= end) return -1;

    arena_start = base;
    arena_end = end;
    frame_count = (end - base) / PAGE_SIZE;
    if (frame_count > MAX_FRAMES) {
        uart_puts("RAM exceeds frame array capacity.\n");
        return -1;
    }

    if (base == 0 && memory_reserve(base, PAGE_SIZE) != 0) return -1;

    size_t metadata_size = frame_count * sizeof(*frames);

    for (int order = 0; order <= MAX_ORDER; order++)
        free_area[order] = NULL;

    for (size_t i = 0; i < frame_count; i++) {
        frames[i].order = -1;
        frames[i].refcount = 0;
        frames[i].prev = NULL;
        frames[i].next = NULL;
        frames[i].pool_id = -1;
    }

    for (size_t i = 0; i < frame_count;) {
        unsigned int order = MAX_ORDER;
        while ((1UL << order) > frame_count - i ||
               i % (1UL << order) != 0)
            order--;
        frames[i].order = order;
        free_list_add(order, &frames[i]);
        i += 1UL << order;
    }
    lists_ready = 1;

    size_t count;
    const struct memory_range *ranges = memory_get_reserved_ranges(&count);
    for (size_t i = 0; i < count; i++) {
        if (buddy_reserve_range(ranges[i].base, ranges[i].size) != 0)
            return -1;
    }
    for (size_t i = 0; i < count; i++) {
        if (buddy_check_reserved_range(ranges[i].base, ranges[i].size) != 0)
            return -1;
    }

    allocator_ready = 1;
    uart_puts("[Buddy init] RAM [");
    uart_hex((unsigned long)arena_start);
    uart_puts(", ");
    uart_hex((unsigned long)arena_end);
    uart_puts("), frames ");
    uart_hex((unsigned long)frame_count);
    uart_puts("\n[Buddy metadata] address ");
    uart_hex((unsigned long)frames);
    uart_puts(", bytes ");
    uart_hex((unsigned long)metadata_size);
    uart_puts("\n[Reservation] all boot ranges excluded PASS\n");
    return 0;
}

void *alloc_pages(unsigned int order) {
    if (!allocator_ready || order > MAX_ORDER) return NULL;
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
    block->pool_id = -1;
    allocations_started = 1;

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

int buddy_reserve_range(uintptr_t base, size_t size) {
    if (!lists_ready || allocations_started) return -1;
    if (size == 0 || size > UINTPTR_MAX - base) return -1;
    uintptr_t end = base + size;

    if (end <= arena_start || base >= arena_end) return 0;

    // 取得 page frame number [start_pfn, end_pfn)
    if (base < arena_start) base = arena_start;
    if (end > arena_end) end = arena_end;

    size_t start_offset = base - arena_start;
    size_t end_offset = end - arena_start;

    size_t start_pfn = start_offset / PAGE_SIZE;
    size_t end_pfn = end_offset / PAGE_SIZE + (end_offset % PAGE_SIZE != 0);

    for (int order = MAX_ORDER; order >= 0; order--) {
        struct page *block = free_area[order];

        while (block != NULL) {
            struct page *next = block->next;
            size_t block_start = block - frames;
            size_t block_end = block_start + (1UL << order);

            if (block_end <= start_pfn || block_start >= end_pfn) {
                block = next;
                continue;
            }

            if (block_start >= start_pfn && block_end <= end_pfn) {
                free_list_remove(order, block);
                block->refcount = 2;
                block->pool_id = -1;
            } else {
                if (order == 0) return -1;

                int split_order = order - 1;
                struct page *right = get_buddy(block, split_order);
                if (right == NULL) return -1;

                free_list_remove(order, block);
                block->order = split_order;
                right->order = split_order;
                block->refcount = 0;
                right->refcount = 0;
                block->pool_id = -1;
                right->pool_id = -1;
                free_list_add(split_order, block);
                free_list_add(split_order, right);
            }
            block = next;
        }
    }

    uart_puts("[Reserve] address [");
    uart_hex((unsigned long)base);
    uart_puts(", ");
    uart_hex((unsigned long)end);
    uart_puts("), pages [");
    uart_hex((unsigned long)start_pfn);
    uart_puts(", ");
    uart_hex((unsigned long)end_pfn);
    uart_puts(")\n");
    return 0;
}

int buddy_check_reserved_range(uintptr_t base, size_t size) {
    if (!lists_ready) return -1;
    if (size == 0 || size > UINTPTR_MAX - base) return -1;
    uintptr_t end = base + size;

    if (end <= arena_start || base >= arena_end) return 0;
    if (base < arena_start) base = arena_start;
    if (end > arena_end) end = arena_end;

    size_t start_pfn = (base - arena_start) / PAGE_SIZE;
    size_t end_offset = end - arena_start;
    size_t end_pfn = end_offset / PAGE_SIZE + (end_offset % PAGE_SIZE != 0);

    for (int order = MAX_ORDER; order >= 0; order--) {
        struct page *prev = NULL;
        size_t visited = 0;
        for (struct page *block = free_area[order]; block != NULL;
             block = block->next) {
            uintptr_t address = (uintptr_t)block;
            uintptr_t metadata_start = (uintptr_t)frames;
            if (address < metadata_start ||
                (address - metadata_start) % sizeof(*frames) != 0 ||
                (address - metadata_start) / sizeof(*frames) >= frame_count)
                return -1;

            if (++visited > frame_count || block->prev != prev ||
                block->order != order || block->refcount != 0)
                return -1;

            size_t block_start = (size_t)(block - frames);
            size_t block_pages = 1UL << order;
            if (block_start >= frame_count ||
                block_pages > frame_count - block_start ||
                block_start % block_pages != 0)
                return -1;
            size_t block_end = block_start + block_pages;

            if (block_start < end_pfn && block_end > start_pfn)
                return -1;
            prev = block;
        }
    }
    return 0;
}
