#include "bootloader.h"
#include "buddy.h"
#include "fdt.h"
#include "kmalloc.h"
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

void start_kernel(uint64_t hartid, const void *fdt) {
    uintptr_t uart_base = fdt_get_uart_base(fdt);
    if (uart_base == 0) {
        while (1) {
        }
    }
    uart_init(uart_base);

    buddy_init();
    kmalloc_init();

    uintptr_t initrd_start_addr;
    uintptr_t initrd_end_addr;
    if (fdt_get_initrd_range(fdt,
                             &initrd_start_addr,
                             &initrd_end_addr) < 0) {
        uart_puts("Failed to get Initrd address.\n");
        while (1) {
        }
    }

    uintptr_t load_limit = (uintptr_t)fdt;
    if (initrd_start_addr < load_limit) {
        load_limit = initrd_start_addr;
    }

#ifdef CONFIG_SELF_RELOCATE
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
            bootloader_load(hartid, fdt, KERNEL_LOAD_ADDR, load_limit);
        } else if (Status == SHELL_ACTION_BUDDY_TEST) {
            buddy_test();
        }
    }
}

