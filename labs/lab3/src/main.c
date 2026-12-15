#include "bootloader.h"
#include "buddy.h"
#include "fdt.h"
#include "kmalloc.h"
#include "memory.h"
#include "sbi.h"
#include "shell.h"
#include "uart.h"

#include <stdint.h>
#include <stddef.h>

static void print_boot_info(uint64_t hartid,
                            const void *fdt,
                            uintptr_t uart_base,
                            uintptr_t initrd_start,
                            uintptr_t initrd_end) {
    uart_puts("\nStarting kernel ...\n");

    uart_puts("Hart ID: ");
    uart_hex(hartid);
    uart_puts("\n");

    uart_puts("FDT Addr: ");
    uart_hex((unsigned long)fdt);
    uart_puts("\n");

    uart_puts("UART Base Addr: ");
    uart_hex((unsigned long)uart_base);
    uart_puts("\n");

    uart_puts("Initrd Start Addr: ");
    uart_hex((unsigned long)initrd_start);
    uart_puts("\n");

    uart_puts("Initrd End Addr: ");
    uart_hex((unsigned long)initrd_end);
    uart_puts("\n");

    uart_puts("Initrd Size: ");
    uart_hex((unsigned long)(initrd_end - initrd_start));
    uart_puts("\n");

    uart_puts("SBI specification version: ");
    uart_hex(sbi_get_spec_version());
    uart_puts("\n");
}

#ifndef CONFIG_SELF_RELOCATE
static void buddy_test(void) {
    void *a = alloc_pages(0);
    void *b = alloc_pages(1);

    uart_puts("a: ");
    uart_hex((unsigned long)a);
    uart_puts("\nb: ");
    uart_hex((unsigned long)b);
    uart_puts("\n");

    if (a != NULL && b != NULL) {
        volatile unsigned char *pa = a;
        volatile unsigned char *pb = b;

        pa[0] = 0xAA;
        pa[4095] = 0xAB;
        pb[0] = 0xBB;
        pb[8191] = 0xBC;

        if (pa[0] == 0xAA && pa[4095] == 0xAB &&
            pb[0] == 0xBB && pb[8191] == 0xBC)
            uart_puts("RAM write/read PASS\n");
        else
           uart_puts("RAM write/read FAIL\n");
    } else {
        uart_puts("RAM allocation FAIL");
    }

    free_pages(a);
    free_pages(b);

    void *c = alloc_pages(10);

    uart_puts("after merge, order-10 address: ");
    uart_hex((unsigned long)c);
    uart_puts("\n");

    free_pages(c);

    void *p = buddy_alloc(4096);
    free_pages(p);

    if (buddy_alloc(0) == NULL && buddy_alloc(4194305UL) == NULL) {
        uart_puts("size rejection PASS\n");
    } else {
        uart_puts("size rejection test FAIL\n");
    }
}

static void chunk_reuse_test(void) {
    void *x = kmalloc(50);
    void *y = kmalloc(50);

    if (x == NULL || y == NULL || x == y) {
        uart_puts("[Chunk test] allocation FAIL\n");
        kfree(x);
        if (y != x)
            kfree(y);
        return;
    }

    volatile unsigned char *x_bytes = x;
    volatile unsigned char *y_bytes = y;
    for (size_t i = 0; i < 50; i++) {
        x_bytes[i] = 0xAA;
        y_bytes[i] = 0xBB;
    }

    uintptr_t old_x_addr = (uintptr_t)x;
    kfree(x);
    void *z = kmalloc(50);

    uart_puts("[Chunk test] old x: ");
    uart_hex((unsigned long)old_x_addr);
    uart_puts(", z: ");
    uart_hex((unsigned long)z);
    uart_puts("\n");

    int passed = z != NULL && (uintptr_t)z == old_x_addr;
    if (z != NULL) {
        volatile unsigned char *z_bytes = z;
        for (size_t i = 0; i < 50; i++)
            z_bytes[i] = 0xCC;

        for (size_t i = 0; i < 50; i++) {
            if (z_bytes[i] != 0xCC || y_bytes[i] != 0xBB)
                passed = 0;
        }
    }

    uart_puts(passed ? "[Chunk test] reuse and isolation PASS\n"
                     : "[Chunk test] reuse and isolation FAIL\n");

    kfree(z);
    if (y != z)
        kfree(y);
}

static void test_alloc_1(void) {
    /* Current buddy limit: 4096 bytes * 2^10. */
    const size_t MAX_ALLOC_SIZE = 4096UL << 10;

    uart_puts("Testing memory allocation...\n");
    char *ptr1 = (char *)kmalloc(4000);
    char *ptr2 = (char *)kmalloc(8000);
    char *ptr3 = (char *)kmalloc(4000);
    char *ptr4 = (char *)kmalloc(4000);

    kfree(ptr1);
    kfree(ptr2);
    kfree(ptr3);
    kfree(ptr4);

    /* Test kmalloc */
    uart_puts("Testing dynamic allocator...\n");
    char *kmem_ptr1 = (char *)kmalloc(16);
    char *kmem_ptr2 = (char *)kmalloc(32);
    char *kmem_ptr3 = (char *)kmalloc(64);
    char *kmem_ptr4 = (char *)kmalloc(128);

    kfree(kmem_ptr1);
    kfree(kmem_ptr2);
    kfree(kmem_ptr3);
    kfree(kmem_ptr4);

    char *kmem_ptr5 = (char *)kmalloc(16);
    char *kmem_ptr6 = (char *)kmalloc(32);

    kfree(kmem_ptr5);
    kfree(kmem_ptr6);

    // Test allocate new page if the cache is not enough
    void *kmem_ptr[102];
    for (int i = 0; i < 100; i++) {
        kmem_ptr[i] = (char *)kmalloc(128);
    }
    for (int i = 0; i < 100; i++) {
        kfree(kmem_ptr[i]);
    }

    // Test exceeding the maximum size
    char *kmem_ptr7 = (char *)kmalloc(MAX_ALLOC_SIZE + 1);
    if (kmem_ptr7 == NULL) {
        uart_puts("Allocation failed as expected for size > MAX_ALLOC_SIZE\n");
    } else {
        uart_puts("Unexpected allocation success for size > MAX_ALLOC_SIZE\n");
        kfree(kmem_ptr7);
    }
}

#endif

static void memreserve_test(void) {
    /* 只包含這個 parser 會讀取的 header 與 reservation map。 */
    struct {
        struct fdt_header header;
        uint32_t entries[8];
    } blob = {0};

    blob.header.magic = __builtin_bswap32(0xd00dfeedU);
    blob.header.totalsize = __builtin_bswap32(sizeof(blob));
    blob.header.off_mem_rsvmap =
        __builtin_bswap32(sizeof(struct fdt_header));

    /*
     * 第一筆：base = 0x80000000，size = 0x20000。
     * 每個數值都是 64 bits，因此各占兩個 32-bit cells。
     */
    blob.entries[0] = 0;
    blob.entries[1] = __builtin_bswap32(0x80000000U);
    blob.entries[2] = 0;
    blob.entries[3] = __builtin_bswap32(0x20000U);

    /* entries[4..7] 已清零，代表結束記號 (base=0, size=0)。 */

    struct memory_range range;
    size_t count = 0;
    int ret;

    ret = fdt_get_memreserve_ranges(&blob, &range, 1, &count);
    uart_puts(ret == 0 && count == 1 &&
              range.base == 0x80000000UL &&
              range.size == 0x20000UL
              ? "[Memreserve] nonempty PASS\n"
              : "[Memreserve] nonempty FAIL\n");

    /* 有一筆資料，卻不提供任何輸出空間，應回傳容量不足。 */
    ret = fdt_get_memreserve_ranges(&blob, &range, 0, &count);
    uart_puts(ret == -1
              ? "[Memreserve] capacity PASS\n"
              : "[Memreserve] capacity FAIL\n");

    /* 宣告資料少一個 byte，讓結束記號不完整。 */
    blob.header.totalsize = __builtin_bswap32(sizeof(blob) - 1);
    ret = fdt_get_memreserve_ranges(&blob, &range, 1, &count);
    uart_puts(ret == -2
              ? "[Memreserve] truncated PASS\n"
              : "[Memreserve] truncated FAIL\n");
}

/* Read RAM bounds and record occupied ranges. */
static void collect_boot_memory(const void *fdt,
                                struct memory_range *ram_out,
                                uintptr_t *initrd_start_out,
                                uintptr_t *initrd_end_out) {
    uintptr_t ram_base;
    size_t ram_size;

    if (fdt_get_memory_range(fdt, &ram_base, &ram_size) < 0) {
        uart_puts("Failed to get RAM range.\n");
        while (1) {
        }
    }

    uart_puts("RAM base: ");
    uart_hex((unsigned long)ram_base);
    uart_puts("\nRAM size: ");
    uart_hex((unsigned long)ram_size);
    uart_puts("\n");

    uintptr_t dtb_base;
    size_t dtb_size;

    if (fdt_get_blob_range(fdt, &dtb_base, &dtb_size) < 0) {
        uart_puts("Failed to get DTB range.\n");
        while (1) {
        }
    }

    uart_puts("DTB base: ");
    uart_hex((unsigned long)dtb_base);
    uart_puts("\nDTB size: ");
    uart_hex((unsigned long)dtb_size);
    uart_puts("\n");

    extern char __image_start[];
    extern char __runtime_end[];

    uintptr_t kernel_start = (uintptr_t)__image_start;
    uintptr_t kernel_end = (uintptr_t)__runtime_end;

    uart_puts("Kernel Start Addr: ");
    uart_hex((unsigned long)kernel_start);
    uart_puts("\nKernel End Addr: ");
    uart_hex((unsigned long)kernel_end);
    uart_puts("\n");

    uintptr_t initrd_start_addr;
    uintptr_t initrd_end_addr;
    if (fdt_get_initrd_range(fdt,
                             &initrd_start_addr,
                             &initrd_end_addr) < 0) {
        uart_puts("Failed to get Initrd address.\n");
        while (1) {
        }
    }

    memory_reservations_init();

    if (memory_reserve(dtb_base, dtb_size) < 0) {
        uart_puts("Failed to reserve dtb memory.\n");
        while (1) {
        }
    }
    if (memory_reserve(kernel_start, kernel_end - kernel_start) < 0) {
        uart_puts("Failed to reserve kernel memory.\n");
        while (1) {
        }
    }
    if (memory_reserve(initrd_start_addr, initrd_end_addr - initrd_start_addr) < 0) {
        uart_puts("Failed to reserve initrd memory.\n");
        while (1) {
        }
    }

    struct memory_range platform_ranges[16];
    size_t platform_count = 0;

    if (fdt_get_reserved_ranges(fdt, platform_ranges, 16,
                                &platform_count) != 0) {
        uart_puts("Failed to read platform reserved ranges.\n");
        while (1) {
        }
    }

    uart_puts("Platform reserved range count: ");
    uart_hex((unsigned long)platform_count);
    uart_puts("\n");

    for (size_t i = 0; i < platform_count; i++) {
        if (memory_reserve(platform_ranges[i].base,
                           platform_ranges[i].size) != 0) {
            uart_puts("Failed to register platform reserved range.\n");
            while (1) {
            }
        }
    }

    struct memory_range memreserve_ranges[16];
    size_t memreserve_count = 0;

    if (fdt_get_memreserve_ranges(fdt, memreserve_ranges, 16,
                                    &memreserve_count) != 0) {
        uart_puts("Failed to read DTB reservation map.\n");
        while (1) {
        }
    }

    uart_puts("DTB reservation map count: ");
    uart_hex((unsigned long)memreserve_count);
    uart_puts("\n");

    for (size_t i = 0; i < memreserve_count; i++) {
        if (memory_reserve(memreserve_ranges[i].base,
                           memreserve_ranges[i].size) != 0) {
            uart_puts("Failed to register DTB reservation.\n");
            while (1) {
            }
        }
    }

    memory_dump_reserved();
    ram_out->base = ram_base;
    ram_out->size = ram_size;
    *initrd_start_out = initrd_start_addr;
    *initrd_end_out = initrd_end_addr;
}

#ifndef CONFIG_SELF_RELOCATE
static void buddy_reservation_test(void) {
    size_t count;
    const struct memory_range *ranges = memory_get_reserved_ranges(&count);
    int passed = startup_alloc(1) == NULL;
    for (size_t i = 0; i < count; i++) {
        if (buddy_reserve_range(ranges[i].base, ranges[i].size) != 0 ||
            buddy_check_reserved_range(ranges[i].base, ranges[i].size) != 0)
            passed = 0;
    }
    uart_puts(passed
              ? "[Reservation] startup handover PASS\n"
              : "[Reservation] startup handover FAIL\n");
}
#endif

void start_kernel(uint64_t hartid, const void *fdt) {
    uintptr_t uart_base = fdt_get_uart_base(fdt);
    if (uart_base == 0) {
        while (1) {
        }
    }
    uart_init(uart_base);

    uintptr_t initrd_start_addr;
    uintptr_t initrd_end_addr;
    struct memory_range ram;
    collect_boot_memory(fdt, &ram, &initrd_start_addr, &initrd_end_addr);

    memreserve_test();
#ifndef CONFIG_SELF_RELOCATE
    if (startup_init(ram.base, ram.size) != 0 ||
        buddy_init(ram.base, ram.size) != 0) {
        uart_puts("Memory initialization failed.\n");
        while (1) {
        }
    }
    memory_dump_reserved();
    buddy_reservation_test();
    kmalloc_init();

    chunk_reuse_test();
    test_alloc_1();
#else
    /* The loader owns no allocator; the non-returning payload takes over RAM. */
    uart_puts("[Loader] allocator deferred to uploaded kernel\n");
#endif

#ifdef CONFIG_SELF_RELOCATE
    uintptr_t load_limit = (uintptr_t)fdt;
    if (initrd_start_addr < load_limit) {
        load_limit = initrd_start_addr;
    }

    if (BOOTLOADER_RELOCATION_ADDR < load_limit) {
        load_limit = BOOTLOADER_RELOCATION_ADDR;
    }
#endif

    const void *initrd_start = (const void *)initrd_start_addr;
    const void *initrd_end = (const void *)initrd_end_addr;

    print_boot_info(hartid,
                    fdt,
                    uart_base,
                    initrd_start_addr,
                    initrd_end_addr);

    while (1) {
        char buffer[64];

        uart_puts("opi-rv2> ");

        to_buffer(buffer, sizeof(buffer));

        enum shell_action Status = command_parser(buffer, initrd_start, initrd_end);

        if (Status == SHELL_ACTION_LOAD) {
#ifdef CONFIG_SELF_RELOCATE
            bootloader_load(hartid, fdt, KERNEL_LOAD_ADDR, load_limit);
#else
            uart_puts("Use the self-relocating bootloader for UART upload.\n");
#endif
        } else if (Status == SHELL_ACTION_BUDDY_TEST) {
#ifndef CONFIG_SELF_RELOCATE
            buddy_test();
#else
            uart_puts("Allocator tests run in the uploaded kernel.\n");
#endif
        }
    }
}
