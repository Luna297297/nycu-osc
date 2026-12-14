#include <limits.h>

#include "fdt.h"
#include "string.h"

static int path_match(const char *cur, const char *tar) {
    const char *c = cur;
    const char *t = tar;

    while (1) {
        if (*c == '@' && (*t == '/' || *t == '\0')) {
            while (*c != '/' && *c != '\0') {
                c++;
            }
            continue;
        }

        if (*c != *t) {
            return 0;
        }

        if (*c == '\0') {
            return 1;
        }

        c++;
        t++;
    }
}

// 32bit endian conversion
static inline uint32_t bswap32(uint32_t x) {
    return ((x & 0x000000ffU) << 24) |
           ((x & 0x0000ff00U) << 8)  |
           ((x & 0x00ff0000U) >> 8)  |
           ((x & 0xff000000U) >> 24);
}


// 將目前 ptr 對齊到第一個大於或等於目前位址的 align-byte aligned address。
static inline const void* align_up(const void* ptr, size_t align) {
    return (const void*)(((uintptr_t)ptr + align - 1) & ~(align - 1));
}

static int parse_address(const void *prop, int len, uintptr_t *value) {
    if (!prop || !value) return -1;
    const uint32_t *cells = (const uint32_t *)prop;

    if (len == sizeof(uint32_t)) {
        *value = bswap32(cells[0]);
    } else if (len == 2 * sizeof(uint32_t)) {
        uint32_t high = bswap32(cells[0]);
        uint32_t low = bswap32(cells[1]);
        *value = ((uint64_t)high << 32) | low;
    } else {
        return -1;
    }

    return 0;
}


int fdt_path_offset(const void* fdt, const char* path) {
    // Parse DTB header
    const struct fdt_header *header = fdt;

    // Validate Magic Number
    uint32_t magic = bswap32(header->magic);
    if (magic != 0xd00dfeed) {
        return -1;
    }

    // Get the addr of structure block
    uint32_t struct_offset = bswap32(header->off_dt_struct);
    const char *struct_base = (const char *)fdt + struct_offset;
    const char *p = struct_base;

    // use char to track current path
    char cur_path[MAX_PATH_LEN];
    cur_path[0] = '\0';
    int idx = 0;

    while (1) {
        const char *token_pos = p;
        // Used to calculate node offset when a matching path is found.

        uint32_t token = bswap32(*(const uint32_t *)p);
        // Read the current token with 32bit endian conversion.

        p += sizeof(uint32_t);
        // Skip cur token (4 bytes).
        // P now points to the token payload.

        if (token == FDT_END) {
            break;
        }
        switch (token) {
            case FDT_BEGIN_NODE : {
                const char *node_name = p;
                const char *name = node_name;

                if (*node_name) {
                    cur_path[idx++] = '/';
                }

                while (*name) {
                    cur_path[idx++] = *name++;
                }
                cur_path[idx] = '\0';

                if (path_match(cur_path, path)) {
                    return (int)(token_pos - struct_base);
                }

                p += (name - node_name) + 1;
                // Used +1 to skip '\0'
                p = align_up(p, 4);

                break;
            }

            case FDT_END_NODE: {

                while(idx > 0) {
                    idx--;

                    if (cur_path[idx] == '/') {
                        cur_path[idx] = '\0';
                        break;
                    }
                }
                break;
            }

            case FDT_PROP: {
                const struct fdt_property *prop = (const struct fdt_property *)p;
                uint32_t len = bswap32(prop->len);

                p += sizeof(struct fdt_property) + len;
                p = align_up(p, 4);
                break;
            }

            case FDT_NOP: {
                break;
            }

            default: {
                return -1;
            }
        }
    }
    return -1;
}

const void* fdt_getprop(const void* fdt,
                        int nodeoffset,
                        const char* name,
                        int* lenp) {
    const struct fdt_header *header = fdt;

    uint32_t struct_offset = bswap32(header->off_dt_struct);
    const char *struct_base = (const char*)fdt + struct_offset;

    uint32_t strings_offset = bswap32(header->off_dt_strings);
    const char *strings_base = (const char *)fdt + strings_offset;

    const char *node = struct_base + nodeoffset;
    const char *p = node;


    p += sizeof(uint32_t); // skip FDT_BEGIN_NODE

    const char *node_name = p; // now p points to node name
    int idx = 0;

    while (*node_name) {
        idx++;
        node_name++;
    }
    p += idx + 1;
    p = align_up(p, 4);

    while (1) {
        uint32_t token = bswap32(*(const uint32_t *)p);
        p += sizeof(uint32_t);

        switch (token) {
            case FDT_END_NODE: {
                return NULL;
            }

            case FDT_PROP: {
                const struct fdt_property *prop = (const struct fdt_property *)p;
                uint32_t nameoff = bswap32(prop -> nameoff);
                uint32_t len = bswap32(prop->len);
                const char *prop_name = strings_base + nameoff;

                if (!strcmp(prop_name, name)) {
                    *lenp = len;
                    return prop->data;
                }

                p += sizeof(struct fdt_property) + len;
                p = align_up(p, 4);
                break;
            }

            case FDT_NOP: {
                break;
            }

            default: {
                return NULL;
            }
        }
    }
}

uintptr_t fdt_get_uart_base(const void* fdt) {
    int offset = fdt_path_offset(fdt, "/soc/serial");

    if (offset < 0) {
        offset = fdt_path_offset(fdt, "/soc/uart");
    }

    if (offset < 0) return 0; // UART node not found

    int len;
    const void* prop = fdt_getprop(fdt, offset, "reg", &len);

    if (!prop) return 0; // Missing "reg" property
    if (len != sizeof(uint32_t) * 4) return 0; // Unexpected reg format

    const uint32_t *reg = (const uint32_t *)prop;

    return ((uint64_t)bswap32(reg[0]) << 32) | bswap32(reg[1]);

}

int fdt_get_initrd_range(const void *fdt,
                        uintptr_t *start,
                        uintptr_t *end) {
    if (start == NULL || end == NULL)
    return -1;

    int offset = fdt_path_offset(fdt, "/chosen");
    if (offset < 0) return -1; // chosen node not found

    int start_len = 0;
    const void *start_prop = fdt_getprop(fdt, offset, "linux,initrd-start", &start_len);

    int end_len = 0;
    const void *end_prop = fdt_getprop(fdt, offset, "linux,initrd-end", &end_len);

    uintptr_t parsed_start;
    if (parse_address(start_prop, start_len, &parsed_start) < 0) return -1;

    uintptr_t parsed_end;
    if (parse_address(end_prop, end_len, &parsed_end) < 0) return -1;

    if (parsed_start >= parsed_end) return -1; // End addr should be greater than start addr

    *start = parsed_start;
    *end = parsed_end;

    return 0;
}

int fdt_get_memory_range(const void *fdt, uintptr_t *base, size_t *size) {
    if (fdt == NULL) return -1;
    if (base == NULL || size == NULL) return -1;

    int root_offset = fdt_path_offset(fdt, "");
    if (root_offset < 0) return -1;

    int addr_len = 0;
    const void *addr_prop = fdt_getprop(fdt, root_offset, "#address-cells", &addr_len);

    int size_len = 0;
    const void *size_prop = fdt_getprop(fdt, root_offset, "#size-cells", &size_len);

    uint32_t address_cells = 2;
    uint32_t size_cells = 1;

    if (addr_prop != NULL) {
        if (addr_len != sizeof(uint32_t)) return -1;
        address_cells = bswap32(*(const uint32_t*)addr_prop);
    }

    if (size_prop != NULL) {
        if (size_len != sizeof(uint32_t)) return -1;
        size_cells = bswap32(*(const uint32_t*)size_prop);
    }

    if (address_cells != 1 && address_cells != 2) return -1;
    if (size_cells != 1 && size_cells != 2) return -1;

    int mem_offset = fdt_path_offset(fdt, "/memory");
    if (mem_offset < 0) return -1;

    int reg_len = 0;
    const void *reg_prop = fdt_getprop(fdt, mem_offset, "reg", &reg_len);

    if (reg_prop == NULL) return -1;

    size_t addr_bytes = address_cells * sizeof(uint32_t);
    size_t size_bytes = size_cells * sizeof(uint32_t);
    size_t entry_bytes = addr_bytes + size_bytes;

    if (reg_len < 0 || (size_t)reg_len < entry_bytes || (size_t)reg_len % entry_bytes != 0) return -1;

    const char *reg = reg_prop;

    uintptr_t parsed_base;
    if (parse_address(reg, addr_bytes, &parsed_base) < 0) return -1;

    uintptr_t parsed_size;
    if (parse_address(reg + addr_bytes, size_bytes, &parsed_size) < 0) return -1;

    if (parsed_size == 0) return -1;
    if (parsed_size > UINTPTR_MAX - parsed_base) return -1;

    *base = parsed_base;
    *size = parsed_size;

    return 0;
}

int fdt_get_blob_range(const void *fdt, uintptr_t *base, size_t *size) {
    if (fdt == NULL) return -1;
    if (base == NULL || size == NULL) return -1;

    const struct fdt_header *header = fdt;

    uintptr_t blob_base = (uintptr_t)fdt;
    uint32_t blob_size = bswap32(header->totalsize);
    uint32_t blob_magic = bswap32(header->magic);

    if (blob_magic != 0xd00dfeedU) return -1;
    if (blob_size < sizeof(struct fdt_header)) return -1;
    if (blob_size > UINTPTR_MAX - blob_base) return -1;

    *base = blob_base;
    *size = blob_size;

    return 0;
}

int fdt_first_subnode(const void *fdt, int parent_offset) {
    // -1: no child; -2: invalid input or format.
    if (fdt == NULL || parent_offset < 0) return -2;
    const struct fdt_header *header = fdt;

    uint32_t magic = bswap32(header->magic);
    if (magic != 0xd00dfeedU) return -2;

    size_t total_size = bswap32(header->totalsize);
    size_t struct_offset = bswap32(header->off_dt_struct);
    size_t struct_size = bswap32(header->size_dt_struct);

    if (total_size < sizeof(struct fdt_header)) return -2;
    if (struct_offset < sizeof(struct fdt_header) ||
        struct_offset % sizeof(uint32_t) != 0) return -2;
    if (struct_offset > total_size ||
        struct_size > total_size - struct_offset) return -2;

    // Validate the offset before forming the parent pointer.
    size_t offset = (size_t)parent_offset;
    if (offset % sizeof(uint32_t) != 0 || offset > struct_size ||
        struct_size - offset < sizeof(uint32_t)) return -2;

    const char *struct_base = (const char *)fdt + struct_offset;
    const char *struct_end = struct_base + struct_size;
    const char *p = struct_base + offset;

    // Skip the parent's BEGIN_NODE, name, terminating NUL and padding.
    uint32_t parent_token = bswap32(*(const uint32_t *)p);
    if (parent_token != FDT_BEGIN_NODE) return -2;
    p += sizeof(uint32_t);

    while (p < struct_end && *p != '\0')
        p++;
    if (p == struct_end) return -2;
    p++; // Skip the terminating NUL before aligning.

    size_t padding = (4 - (size_t)(p - struct_base) % 4) % 4;
    if (padding > (size_t)(struct_end - p)) return -2;
    p += padding;

    while (1) {
        if ((size_t)(struct_end - p) < sizeof(uint32_t)) return -2;
        const char *token_pos = p;
        uint32_t token = bswap32(*(const uint32_t *)p);
        p += sizeof(uint32_t);

        switch (token) {
            case FDT_BEGIN_NODE: {
                // This is the first child, not the parent we skipped above.
                size_t child_offset = (size_t)(token_pos - struct_base);
                if (child_offset > INT_MAX) return -2;
                return (int)child_offset;
            }

            case FDT_END_NODE:
                return -1;

            case FDT_PROP: {
                if ((size_t)(struct_end - p) < sizeof(struct fdt_property))
                    return -2;
                const struct fdt_property *prop =
                    (const struct fdt_property *)p;
                uint32_t len = bswap32(prop->len);

                p += sizeof(struct fdt_property);
                if (len > (size_t)(struct_end - p)) return -2;
                p += len;

                padding = (4 - (size_t)(p - struct_base) % 4) % 4;
                if (padding > (size_t)(struct_end - p)) return -2;
                p += padding;
                break;
            }

            case FDT_NOP:
                break;

            default:
                return -2;
        }
    }
}

int fdt_next_subnode(const void *fdt, int node_offset) {
    if (fdt == NULL || node_offset < 0) return -2;
    const struct fdt_header *header = fdt;

    if (bswap32(header->magic) != 0xd00dfeedU) return -2;

    size_t total_size = bswap32(header->totalsize);
    size_t struct_offset = bswap32(header->off_dt_struct);
    size_t struct_size = bswap32(header->size_dt_struct);

    if (total_size < sizeof(struct fdt_header)) return -2;
    if (struct_offset < sizeof(struct fdt_header) ||
        struct_offset % sizeof(uint32_t) != 0) return -2;
    if (struct_offset > total_size ||
        struct_size > total_size - struct_offset) return -2;

    size_t offset = (size_t)node_offset;
    if (offset % sizeof(uint32_t) != 0 || offset > struct_size ||
        struct_size - offset < sizeof(uint32_t)) return -2;

    const char *struct_base = (const char *)fdt + struct_offset;
    const char *struct_end = struct_base + struct_size;
    const char *p = struct_base + offset;

    uint32_t child_begin_token = bswap32(*(const uint32_t *)p);
    if (child_begin_token != FDT_BEGIN_NODE) return -2;
    p += sizeof(uint32_t);

    while (p < struct_end && *p != '\0')
        p++;
    if (p == struct_end) return -2;
    p++; // Skip the terminating NUL before aligning.

    size_t padding = (4 - (size_t)(p - struct_base) % 4) % 4;
    if (padding > (size_t)(struct_end - p)) return -2;
    p += padding;

    int depth = 1;

    while (1) {
        if ((size_t)(struct_end - p) < sizeof(uint32_t)) return -2;
        const char *token_pos = p;
        uint32_t token = bswap32(*(const uint32_t *)p);
        p += sizeof(uint32_t);

        switch (token) {
            case FDT_BEGIN_NODE: {
                if (depth == 0) {
                    size_t sibling_offset = (size_t)(token_pos - struct_base);
                    if (sibling_offset > INT_MAX) return -2;

                    return (int)sibling_offset;
                }

                depth++;
                while (p < struct_end && *p != '\0') p++;
                if (p == struct_end) return -2;
                p++;

                padding = (4 - (size_t)(p - struct_base) % 4) % 4;
                if (padding > (size_t)(struct_end - p)) return -2;

                p += padding;
                break;
            }

            case FDT_END_NODE:
                if (depth == 0) return -1;

                depth--;
                break;

            case FDT_PROP: {
                if (depth == 0) return -2;

                if ((size_t)(struct_end - p) < sizeof(struct fdt_property))
                    return -2;
                const struct fdt_property *prop =
                    (const struct fdt_property *)p;
                uint32_t len = bswap32(prop->len);

                p += sizeof(struct fdt_property);
                if (len > (size_t)(struct_end - p)) return -2;
                p += len;

                padding = (4 - (size_t)(p - struct_base) % 4) % 4;
                if (padding > (size_t)(struct_end - p)) return -2;
                p += padding;
                break;
            }

            case FDT_NOP:
                break;

            default:
                return -2;
        }
    }
}

int fdt_get_reserved_ranges(const void *fdt, struct memory_range *ranges, size_t capacity, size_t *count) {
    // 0: success, -1 : reserved failed, -2 invalid input or format

    if (fdt == NULL) return -2;
    if (capacity > 0 && ranges == NULL) return -2;
    if (count == NULL) return -2;

    int offset = fdt_path_offset(fdt, "/reserved-memory");
    if (offset < 0) {
        *count = 0;
        return 0;
    }

    int addr_len = 0;
    const void *addr_cell = fdt_getprop(fdt, offset, "#address-cells", &addr_len);

    int size_len = 0;
    const void *size_cell = fdt_getprop(fdt, offset, "#size-cells", &size_len);

    if (addr_cell == NULL || size_cell == NULL) return -2;
    if (addr_len != sizeof(uint32_t) || size_len != sizeof(uint32_t)) return -2;

    uint32_t addr_cell_cnt = bswap32(*(const uint32_t *)addr_cell);
    uint32_t size_cell_cnt = bswap32(*(const uint32_t *)size_cell);

    if (addr_cell_cnt != 1 && addr_cell_cnt != 2) return -2;
    if (size_cell_cnt != 1 && size_cell_cnt != 2) return -2;

    int ranges_len = 0;
    const void *ranges_prop = fdt_getprop(fdt, offset, "ranges", &ranges_len);
    if (ranges_prop == NULL || ranges_len != 0) return -2;

    size_t addr_bytes = addr_cell_cnt * sizeof(uint32_t);
    size_t size_bytes = size_cell_cnt * sizeof(uint32_t);
    size_t entry_bytes = addr_bytes + size_bytes;

    size_t used = 0;
    int child = fdt_first_subnode(fdt, offset);

    while (child >= 0) {
        int child_reg_len = 0;
        const void *child_reg_prop = fdt_getprop(fdt, child, "reg", &child_reg_len);

        if (child_reg_prop == NULL) {
            /* Linux's unassigned CMA request is not a live physical range.
             * This kernel has no CMA clients. Do not invent a base address;
             * other unsupported size-only reservations still fail closed.
             */
            int size_len = 0, cma_len = 0, reusable_len = 0, no_map_len = 0;
            const void *requested = fdt_getprop(fdt, child, "size", &size_len);
            const void *cma = fdt_getprop(fdt, child, "linux,cma-default", &cma_len);
            const void *reusable = fdt_getprop(fdt, child, "reusable", &reusable_len);
            const void *no_map = fdt_getprop(fdt, child, "no-map", &no_map_len);
            uintptr_t requested_size;
            if (requested == NULL || size_len != (int)size_bytes ||
                cma == NULL || cma_len != 0 ||
                reusable == NULL || reusable_len != 0 || no_map != NULL ||
                parse_address(requested, size_len, &requested_size) != 0 ||
                requested_size == 0)
                return -2;
            child = fdt_next_subnode(fdt, child);
            continue;
        }

        if (child_reg_len < 0 || (size_t)child_reg_len < entry_bytes || (size_t)child_reg_len % entry_bytes != 0) return -2;

        const char *reg = child_reg_prop;

        for (size_t pos = 0; pos < (size_t)child_reg_len; pos += entry_bytes) {
            uintptr_t child_base;
            uintptr_t child_size;

            if (parse_address(reg + pos, (int)addr_bytes, &child_base) < 0) return -2;
            if (parse_address(reg + pos + addr_bytes, (int)size_bytes, &child_size) < 0) return -2;

            if (child_size == 0 || child_size > UINTPTR_MAX - child_base) return -2;
            if (used >= capacity) return -1;

            ranges[used].base = child_base;
            ranges[used].size = child_size;

            used++;
        }

        child = fdt_next_subnode(fdt, child);
    }

    if (child != -1) return -2;

    *count = used;
    return 0;
}

int fdt_get_memreserve_ranges(const void *fdt, struct memory_range *ranges, size_t capacity, size_t *count) {
    if (fdt == NULL) return -2;
    if (capacity > 0 && ranges == NULL) return -2;
    if (count == NULL) return -2;

    const struct fdt_header *header = fdt;
    if (bswap32(header->magic) != 0xd00dfeedU) return -2;

    size_t total_size = bswap32(header->totalsize);
    size_t reserve_offset = bswap32(header->off_mem_rsvmap);

    if (total_size < sizeof(struct fdt_header)) return -2;
    if (reserve_offset < sizeof(struct fdt_header) ||
        reserve_offset % 8 != 0) return -2;
    if (reserve_offset > total_size || total_size - reserve_offset < 16) return -2;

    const char *p = (const char *)fdt + reserve_offset;
    const char *dtb_end = (const char *)fdt + total_size;
    size_t used = 0;

    while (p != dtb_end) {
        if ((size_t)(dtb_end - p) < 16) return -2;

        uintptr_t reserved_base;
        uintptr_t reserved_size;

        if (parse_address(p, 8, &reserved_base) < 0) return -2;
        if (parse_address(p + 8, 8, &reserved_size) < 0) return -2;

        if (reserved_base == 0 && reserved_size == 0) {
            *count = used;
            return 0;
        }

        if (reserved_size == 0 || reserved_size > UINTPTR_MAX - reserved_base) return -2;
        if (used >= capacity) return -1;

        ranges[used].base = reserved_base;
        ranges[used].size = reserved_size;

        used++;
        p += 16;
    }
    return -2;
}
