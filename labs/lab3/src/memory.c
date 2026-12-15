#include "memory.h"
#include "uart.h"

#define MAX_RESERVED_RANGES 64

static struct memory_range reserved_ranges[MAX_RESERVED_RANGES];
static size_t reserved_count;
static uintptr_t startup_cursor;
static uintptr_t startup_end;
static int startup_active;

void memory_reservations_init(void) {
    reserved_count = 0;
    startup_active = 0;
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

int startup_init(uintptr_t base, size_t size) {
    startup_active = 0;
    if (size == 0 || size > UINTPTR_MAX - base) return -1;
    uintptr_t end = base + size;
    size_t padding = (PAGE_SIZE - base % PAGE_SIZE) % PAGE_SIZE;
    if (padding > size) return -1;
    base += padding;
    end -= end % PAGE_SIZE;
    if (base >= end) return -1;

    startup_cursor = base;
    startup_end = end;
    startup_active = 1;
    return 0;
}

void *startup_alloc(size_t size) {
    if (!startup_active || size == 0) return NULL;

    size_t pages = size / PAGE_SIZE;
    if (size % PAGE_SIZE != 0) pages++;
    if (pages > SIZE_MAX / PAGE_SIZE) return NULL;

    size_t bytes = pages * PAGE_SIZE;
    uintptr_t candidate = startup_cursor;
    if (candidate == 0) candidate = PAGE_SIZE;

    while (candidate < startup_end && bytes <= startup_end - candidate) {
        uintptr_t end = candidate + bytes;
        int overlap = 0;

        for (size_t i = 0; i < reserved_count; i++) {
            uintptr_t reserved_start = reserved_ranges[i].base;
            uintptr_t reserved_end = reserved_start + reserved_ranges[i].size;
            if (end <= reserved_start || candidate >= reserved_end) continue;

            size_t padding = (PAGE_SIZE - reserved_end % PAGE_SIZE) % PAGE_SIZE;
            if (padding > UINTPTR_MAX - reserved_end) return NULL;

            candidate = reserved_end + padding;
            overlap = 1;
            break;
        }
        if (overlap) continue;

        if (memory_reserve(candidate, bytes) != 0) return NULL;
        startup_cursor = end;

        uart_puts("[Startup alloc] address ");
        uart_hex((unsigned long)candidate);
        uart_puts(", bytes ");
        uart_hex((unsigned long)bytes);
        uart_puts("\n");
        return (void *)candidate;
    }
    return NULL;
}

void startup_finish(void) {
    startup_active = 0;
}
