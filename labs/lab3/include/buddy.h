#ifndef BUDDY_H
#define BUDDY_H

#include <stddef.h>

void buddy_init(void);
void *alloc_pages(unsigned int order);
void *buddy_alloc(size_t size);
void free_pages(void *ptr);


#endif