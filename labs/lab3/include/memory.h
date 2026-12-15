#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>
#include <stdint.h>

#define PAGE_SIZE 4096UL

struct memory_range {
    uintptr_t base;
    size_t size;
};

// Clear the reservation list during early boot.
void memory_reservations_init(void);

// Record a reserved range; return 0 on success, -1 on failure.
int memory_reserve(uintptr_t base, size_t size);

void memory_dump_reserved(void);

const struct memory_range *memory_get_reserved_ranges(size_t *count);

int startup_init(uintptr_t base, size_t size);
void *startup_alloc(size_t size);
void startup_finish(void);

#endif
