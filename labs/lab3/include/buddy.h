#ifndef BUDDY_H
#define BUDDY_H

#include <stddef.h>
#include <stdint.h>

/* startup_init() and all boot reservations must precede this call. */
int buddy_init(uintptr_t base, size_t size);
void *alloc_pages(unsigned int order);
void *buddy_alloc(size_t size);
void free_pages(void *ptr);

int buddy_set_pool(void *page_ptr, int pool_id);
int buddy_get_pool(void *page_ptr);

/* Initialization only, before the first normal allocation. */
int buddy_reserve_range(uintptr_t base, size_t size);
int buddy_check_reserved_range(uintptr_t base, size_t size);

#endif
