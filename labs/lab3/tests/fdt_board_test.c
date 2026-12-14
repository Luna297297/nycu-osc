#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "fdt.h"

/* Offline validation of the actual Lab2 OrangePi DTB, not a board boot test. */
int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0);
    rewind(file);
    void *blob = malloc((size_t)length);
    assert(blob != NULL);
    assert(fread(blob, 1, (size_t)length, file) == (size_t)length);
    fclose(file);

    uintptr_t base;
    size_t size;
    assert(fdt_get_memory_range(blob, &base, &size) == 0);
    assert(base == 0 && size == 0x80000000UL);

    struct memory_range ranges[16];
    size_t count;
    assert(fdt_get_reserved_ranges(blob, ranges, 16, &count) == 0);
    assert(count == 9); /* Nine reg regions plus one unassigned Linux CMA request. */
    int found_heap = 0, found_dpu = 0;
    for (size_t i = 0; i < count; i++) {
        if (ranges[i].base == 0x30000000UL && ranges[i].size == 0x200000)
            found_heap = 1;
        if (ranges[i].base == 0x2ff40000UL && ranges[i].size == 0xc0000)
            found_dpu = 1; /* Located after CMA: sibling traversal must continue. */
    }
    assert(found_heap && found_dpu);
    assert(fdt_get_reserved_ranges(blob, ranges, 8, &count) == -1);
    assert(fdt_get_memreserve_ranges(blob, ranges, 16, &count) == 0);
    free(blob);
    puts("OrangePi DTB first RAM region, static reservations and CMA policy PASS");
    return 0;
}
