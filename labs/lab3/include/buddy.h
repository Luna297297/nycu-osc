#ifndef BUDDY_H
#define BUDDY_H

#include <stddef.h>

void buddy_init(void);
void *alloc_pages(unsigned int order);
void *buddy_alloc(size_t size);
void free_pages(void *ptr);

int buddy_set_pool(void *page_ptr, int pool_id);
int buddy_get_pool(void *page_ptr);

#endif
