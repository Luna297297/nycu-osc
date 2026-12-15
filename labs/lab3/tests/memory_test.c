#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/mman.h>

#include "buddy.h"
#include "kmalloc.h"
#include "memory.h"

#define TEST_PAGES 1100
_Alignas(4096) static unsigned char ram[TEST_PAGES * PAGE_SIZE];

void uart_puts(const char *s) { (void)s; }
void uart_hex(unsigned long value) { (void)value; }

static uintptr_t ram_base(void) { return (uintptr_t)ram; }

static void startup_test(void) {
    uintptr_t base = ram_base();
    memory_reservations_init();
    assert(startup_init(base, 8 * PAGE_SIZE) == 0);
    assert(memory_reserve(base + 2 * PAGE_SIZE, 2 * PAGE_SIZE) == 0);
    assert(memory_reserve(base + 100, 2 * PAGE_SIZE) == 0);
    assert(startup_alloc(1) == (void *)(base + 4 * PAGE_SIZE));
    assert(startup_alloc(PAGE_SIZE + 1) == (void *)(base + 5 * PAGE_SIZE));
    assert(startup_alloc(2 * PAGE_SIZE) == NULL);
    assert(startup_alloc(PAGE_SIZE) == (void *)(base + 7 * PAGE_SIZE));
    assert(startup_alloc(1) == NULL);
    startup_finish();
    assert(startup_alloc(1) == NULL);

    memory_reservations_init();
    assert(startup_init(base, sizeof(ram)) == 0);
    assert(startup_alloc(0) == NULL);
    assert(startup_alloc(SIZE_MAX) == NULL);
    assert(memory_reserve(UINTPTR_MAX, 2) == -1);
    for (int i = 0; i < 64; i++)
        assert(memory_reserve(base, 1) == 0);
    assert(startup_alloc(1) == NULL);
    assert(startup_init(UINTPTR_MAX, 2) == -1);
    assert(startup_alloc(1) == NULL);
    puts("startup alignment, overlap, bounds, capacity and handover PASS");
}

static int touches_boot_range(uintptr_t address, size_t bytes) {
    size_t count;
    const struct memory_range *ranges = memory_get_reserved_ranges(&count);
    for (size_t i = 0; i < count; i++) {
        if (address < ranges[i].base + ranges[i].size &&
            address + bytes > ranges[i].base)
            return 1;
    }
    return 0;
}

static void buddy_runtime_test(void) {
    uintptr_t base = ram_base();
    memory_reservations_init();
    assert(memory_reserve(base + 20 * PAGE_SIZE + 100, PAGE_SIZE) == 0);
    assert(memory_reserve(base + 32 * PAGE_SIZE, 4 * PAGE_SIZE) == 0);
    assert(memory_reserve(base + sizeof(ram) - 1, 2) == 0);
    assert(startup_init(base, sizeof(ram)) == 0);
    assert(buddy_init(base, sizeof(ram)) == 0);
    assert(startup_alloc(1) == NULL);

    assert(buddy_check_reserved_range(base + 24 * PAGE_SIZE - 1, 2) == -1);
    assert(buddy_reserve_range(base + 24 * PAGE_SIZE - 1, 2) == 0);
    assert(buddy_reserve_range(base + 24 * PAGE_SIZE - 1, 2) == 0);
    assert(buddy_check_reserved_range(base + 24 * PAGE_SIZE - 1, 2) == 0);
    assert(buddy_reserve_range(base - 2 * PAGE_SIZE, PAGE_SIZE) == 0);
    assert(buddy_reserve_range(base, 0) == -1);
    assert(buddy_reserve_range(UINTPTR_MAX, 2) == -1);
    free_pages((void *)(base + 20 * PAGE_SIZE));

    void *allocated[TEST_PAGES];
    unsigned char seen[TEST_PAGES] = {0};
    size_t count = 0;
    for (;;) {
        void *ptr = alloc_pages(0);
        if (ptr == NULL) break;
        uintptr_t address = (uintptr_t)ptr;
        assert(count < TEST_PAGES);
        assert(address >= base && address < base + sizeof(ram));
        assert(address % PAGE_SIZE == 0);
        size_t index = (address - base) / PAGE_SIZE;
        assert(!seen[index]);
        assert(index != 23 && index != 24);
        assert(!touches_boot_range(address, PAGE_SIZE));
        seen[index] = 1;
        allocated[count++] = ptr;
        unsigned char *bytes = ptr;
        bytes[0] = 0xAA;
        bytes[PAGE_SIZE - 1] = 0xBB;
    }
    assert(count > 1000);
    assert(seen[TEST_PAGES - 2]);  /* A non-MAX_ORDER tail remains usable. */
    assert(!seen[TEST_PAGES - 1]); /* Unaligned end reservation covers last page. */
    assert(buddy_reserve_range(base + 100 * PAGE_SIZE, 1) == -1);
    while (count > 0) {
        unsigned char *bytes = allocated[--count];
        assert(bytes[0] == 0xAA && bytes[PAGE_SIZE - 1] == 0xBB);
        free_pages(bytes);
    }

    void *block = alloc_pages(8);
    assert(block != NULL);
    assert(((uintptr_t)block - base) / PAGE_SIZE % (1UL << 8) == 0);
    free_pages(block);
    puts("runtime mapping, reservation, exhaustion, tail and coalescing PASS");

    kmalloc_init();
    void *chunks[100];
    for (size_t i = 0; i < 100; i++) {
        chunks[i] = kmalloc(128);
        assert(chunks[i] != NULL);
        assert(!touches_boot_range((uintptr_t)chunks[i], 128));
        for (size_t j = 0; j < i; j++) assert(chunks[i] != chunks[j]);
        ((unsigned char *)chunks[i])[0] = (unsigned char)i;
        ((unsigned char *)chunks[i])[127] = (unsigned char)i;
    }
    for (size_t i = 0; i < 100; i++) {
        assert(((unsigned char *)chunks[i])[0] == (unsigned char)i);
        assert(((unsigned char *)chunks[i])[127] == (unsigned char)i);
        kfree(chunks[i]);
    }
    void *large = kmalloc(8000);
    assert(large != NULL && !touches_boot_range((uintptr_t)large, 8192));
    kfree(large);
    assert(kmalloc(0) == NULL);
    assert(kmalloc((PAGE_SIZE << 10) + 1) == NULL);
    puts("chunk refill, isolation and unified small/large allocation PASS");
}

static void partial_ram_test(void) {
    uintptr_t base = ram_base();
    memory_reservations_init();
    assert(startup_init(base + 123, 8 * PAGE_SIZE - 123) == 0);
    assert(buddy_init(base + 123, 8 * PAGE_SIZE - 123) == 0);
    void *pages[8];
    size_t count = 0;
    void *ptr;
    while ((ptr = alloc_pages(0)) != NULL) {
        assert(count < 8);
        assert((uintptr_t)ptr >= base + PAGE_SIZE);
        assert((uintptr_t)ptr + PAGE_SIZE <= base + 8 * PAGE_SIZE);
        pages[count++] = ptr;
    }
    assert(count == 6);  /* Seven complete pages, one used for metadata. */
    while (count > 0) free_pages(pages[--count]);
    puts("unaligned RAM boundaries and short initial blocks PASS");
}

static void large_ram_test(void) {
    size_t size = 2UL * 1024 * 1024 * 1024;
    void *memory = mmap(NULL, size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    assert(memory != MAP_FAILED);
    uintptr_t base = (uintptr_t)memory;
    memory_reservations_init();
    assert(memory_reserve(base, PAGE_SIZE) == 0);
    assert(startup_init(base, size) == 0);
    assert(buddy_init(base, size) == 0);
    size_t count;
    const struct memory_range *ranges = memory_get_reserved_ranges(&count);
    assert(count == 2 && ranges[1].size == (size / PAGE_SIZE) * 32);
    assert(buddy_check_reserved_range(ranges[1].base, ranges[1].size) == 0);
    void *block = alloc_pages(10);
    assert(block != NULL && !touches_boot_range((uintptr_t)block, PAGE_SIZE << 10));
    free_pages(block);
    assert(munmap(memory, size) == 0);
    puts("2 GiB first-region scale and dynamic 16 MiB frame array PASS");
}

int main(void) {
    startup_test();
    buddy_runtime_test();
    partial_ram_test();
    large_ram_test();
    return 0;
}
