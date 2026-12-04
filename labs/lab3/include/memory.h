#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>
#include <stdint.h>

struct memory_range {
    uintptr_t base;
    size_t size;
};

// Clear the reservation list during early boot.
void memory_reservations_init(void);

// Record a reserved range; return 0 on success, -1 on failure.
int memory_reserve(uintptr_t base, size_t size);

void memory_dump_reserved(void);

#endif
