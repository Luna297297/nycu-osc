# NYCU OSC Lab3 — Memory Allocator

Lab 3 adds physical memory allocation to the freestanding RISC-V kernel from Lab 2. The kernel reads the RAM layout from the device tree, protects memory already in use, and initializes a buddy allocator and a small-object allocator. A startup allocator provides the space for the buddy allocator’s frame array.

## Architecture Overview

```text
                 Lab 3 Kernel Entry
                          │
                          │ Read the first RAM region from the DTB
                          │ Record kernel, DTB, initrd, and platform reservations
                          ▼
                  Startup Allocator
                          │
                          │ Find page-aligned space for the frame array
                          │ Add that space to the reservation list
                          ▼
                   Buddy Initialization
                          │
                          │ Initialize the frame array and build free lists
                          │ Exclude and verify all reserved ranges
                          │ Disable the startup allocator
                          ▼
                      kmalloc(size)
                    ┌─────┴─────┐
                    │           │
             Up to 2048 B    Over 2048 B
                    │           │
                    ▼           │
               Chunk Pools      │
                    │           │
                    │ Refill    │ Direct allocation
                    │ if empty  │
                    ▼           ▼
                   Buddy Allocator
                          │
                          ▼
                   4 KiB Page Frames
```

- **Buddy allocator** manages contiguous blocks of 4 KiB pages up to order 10 (4 MiB). Allocation splits larger blocks as needed. Freeing merges a block with its buddy when both are free and have the same order. Frame metadata lookup is O(1), and allocation and free are O(log n) in the number of managed pages.
- **Dynamic allocator** uses eight chunk pools with sizes from 16 to 2048 bytes. An empty pool requests a page from buddy. Larger requests go directly to buddy. `kfree()` uses page metadata to select the release path.
- **Startup allocator** finds a contiguous, page-aligned range for the frame array by skipping recorded reservations. It adds the frame array to the reservation list before buddy begins serving allocation requests.

## Build and Run

Run these commands from the repository root. The default toolchain is `riscv64-unknown-elf`.

### QEMU

```bash
make -C labs/lab3 BOARD=qemu run
```

The kernel runs its allocator tests at boot and then opens the shell.

### OrangePi RV2

Use the [Lab 2 self-relocating bootloader](../lab2/README.md) already installed on the board. Build the Lab 3 kernel for OrangePi:

```bash
make -C labs/lab3 BOARD=orangepi uploaded-kernel
```

At the Lab 2 `opi-rv2>` prompt, enter `load`. Then send the kernel from the host over the same UART device:

```bash
python3 labs/lab2/tools/send.py /dev/ttyUSB0 labs/lab3/kernel.bin
```

Replace `/dev/ttyUSB0` with your serial device. If your serial terminal holds the port exclusively, close it after entering `load`. On Linux, set the port to raw mode with `stty -F /dev/ttyUSB0 115200 raw -echo -crtscts` and use `cat /dev/ttyUSB0` in a separate terminal to read the output while uploading.

The loader starts Lab 3 at `0x00200000`. Kernel updates go over UART, so the Lab 2 boot image can stay on the SD card.

## Demo and Verification

At the Lab 3 `opi-rv2>` prompt, run `buddy test` to exercise split, merge, RAM read/write, and rejection of an allocation larger than 4 MiB. The boot tests cover chunk reuse and isolation, and allocate 100 chunks of 128 bytes to exercise pool refill. Run `ls` and `cat <filename>` to check initrd access.

| Platform | Verified behavior |
|---|---|
| QEMU virt | Direct boot at multiple RAM sizes, UART upload, allocator tests, and shell/initrd regression |
| OrangePi RV2 | UART upload from the Lab 2 loader, buddy and chunk tests, and `ls` / `cat` |

On OrangePi, the kernel managed the first **2 GiB** of RAM and allocated a **16 MiB** frame array. The startup log showed that the frame array was reserved and that all recorded boot reservations were excluded from the buddy free lists.

## Known Limitations

- The allocator manages only the first RAM region reported by the device tree.
- Empty chunk-pool pages remain with their pools for reuse.
