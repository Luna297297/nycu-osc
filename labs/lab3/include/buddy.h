#ifndef BUDDY_H
#define BUDDY_H

void buddy_init(void);
void *alloc_pages(unsigned int order);
void free_pages(void *ptr);

#endif