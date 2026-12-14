#include "memory.h"
#include "uart.h"

#define MAX_RESERVED_RANGES 64

static struct memory_range reserved_ranges[MAX_RESERVED_RANGES];
static size_t reserved_count;

void memory_reservations_init(void) {
    reserved_count = 0;
}

int memory_reserve(uintptr_t base, size_t size) {
    if (size == 0) return -1;
    if (reserved_count >= MAX_RESERVED_RANGES) return -1;
    if (size > UINTPTR_MAX - base) return -1;

    struct memory_range r1;
    r1.base = base;
    r1.size = size;

    reserved_ranges[reserved_count] = r1;
    reserved_count++;
    return 0;
}

void memory_dump_reserved(void) {
    for (size_t i = 0; i < reserved_count; i++) {
        uart_puts("Base addr: ");
        uart_hex((unsigned long)reserved_ranges[i].base);
        uart_puts("\nSize: ");
        uart_hex((unsigned long)reserved_ranges[i].size);
        uart_puts("\n");
    }
}

const struct memory_range *memory_get_reserved_ranges(size_t *count) {
    if (count != NULL) *count = reserved_count;
    return reserved_ranges;
}
