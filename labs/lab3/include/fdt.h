#ifndef FDT_H
#define FDT_H

#include <stddef.h>
#include <stdint.h>
#include "memory.h"

#define FDT_BEGIN_NODE 0x00000001
#define FDT_END_NODE   0x00000002
#define FDT_PROP       0x00000003
#define FDT_NOP        0x00000004
#define FDT_END        0x00000009

#define MAX_PATH_LEN   256

/* FDT Structures */
struct fdt_header {
    uint32_t magic;
    uint32_t totalsize;
    uint32_t off_dt_struct;
    uint32_t off_dt_strings;
    uint32_t off_mem_rsvmap;
    uint32_t version;
    uint32_t last_comp_version;
    uint32_t boot_cpuid_phys;
    uint32_t size_dt_strings;
    uint32_t size_dt_struct;
};

struct fdt_property {
    uint32_t len;
    uint32_t nameoff;
    char data[];
};

/* Public APIs */
int fdt_path_offset(const void* fdt, const char* path);

const void* fdt_getprop(const void* fdt,
                        int nodeoffset,
                        const char* name,
                        int* lenp);

uintptr_t fdt_get_uart_base(const void *fdt);

int fdt_get_initrd_range(const void *fdt,
                        uintptr_t *start,
                        uintptr_t *end);

int fdt_get_memory_range(const void *fdt,
                         uintptr_t *base,
                         size_t *size);

int fdt_get_blob_range(const void *fdt,
                       uintptr_t *base,
                       size_t *size);

int fdt_first_subnode(const void *fdt, int parent_offset);
int fdt_next_subnode(const void *fdt, int node_offset);

int fdt_get_reserved_ranges(const void *fdt,
                            struct memory_range *ranges,
                            size_t capacity,
                            size_t *count);

int fdt_get_memreserve_ranges(const void *fdt,
                              struct memory_range *ranges,
                              size_t capacity,
                              size_t *count);

#endif
