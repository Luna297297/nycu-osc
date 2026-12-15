"""Boot the existing QEMU images and check memory logs plus shell regression.

Run from any directory after building kernel.bin (and bootloader.bin for --upload).
"""
import argparse
import os
from pathlib import Path
import re
import select
import struct
import subprocess
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ram", type=int, default=256, help="RAM in MiB")
    parser.add_argument("--upload", action="store_true")
    args = parser.parse_args()
    lab = Path(__file__).resolve().parents[1]
    root = lab.parents[1]
    image = lab / ("bootloader.bin" if args.upload else "kernel.bin")
    commands = [b"help\n", b"ls\n", b"cat osc.txt\n", b"info\n", b"buddy test\n"]
    if args.upload:
        payload = (lab / "kernel.bin").read_bytes()
        commands.insert(0, b"load\nBOOT" + struct.pack("<I", len(payload)) + payload)

    process = subprocess.Popen(
        ["qemu-system-riscv64", "-M", "virt", "-m", f"{args.ram}M",
         "-kernel", str(image), "-initrd", str(root / "exercises/ex22/initramfs.cpio"),
         "-display", "none", "-serial", "stdio", "-monitor", "none"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = bytearray()
    prompts = 0
    complete = False
    deadline = time.monotonic() + 30
    try:
        while time.monotonic() < deadline:
            ready, _, _ = select.select([process.stdout], [], [], 0.2)
            if not ready:
                if process.poll() is not None:
                    break
                continue
            chunk = os.read(process.stdout.fileno(), 65536)
            if not chunk:
                break
            output.extend(chunk)
            seen = output.count(b"opi-rv2> ")
            if seen > prompts:
                prompts = seen
                if prompts <= len(commands):
                    process.stdin.write(commands[prompts - 1])
                    process.stdin.flush()
                else:
                    complete = True
                    break
    finally:
        process.terminate()
        try:
            tail, _ = process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            tail, _ = process.communicate()
        output.extend(tail)

    log = output.decode(errors="replace")
    mode = "upload" if args.upload else "direct"
    path = Path(f"/tmp/lab3-qemu-{mode}-{args.ram}M.log")
    path.write_text(log)
    assert complete, f"Shell did not complete regression; see {path}"
    assert "FAIL" not in log and "initialization failed" not in log, path
    for expected in (
        "[Memreserve] nonempty PASS", "[Memreserve] capacity PASS",
        "[Memreserve] truncated PASS", "all boot ranges excluded PASS",
        "[Reservation] startup handover PASS",
        "reuse and isolation PASS", "RAM write/read PASS", "size rejection PASS",
        "Allocation failed as expected", "osc.txt", "penguin.txt",
        "opi-rv2> cat osc.txt", "OpenSBI specification version"):
        assert expected in log, f"Missing {expected}; see {path}"
    assert "Archive Error" not in log, path

    # Every page allocation must avoid every registered boot range, including metadata.
    reserved = [(int(base, 16), int(size, 16)) for base, size in re.findall(
        r"Base addr: (0x[0-9a-f]+)\s+Size: (0x[0-9a-f]+)", log)]
    allocations = re.findall(r"\[Alloc\] address (0x[0-9a-f]+), order (0x[0-9a-f]+)", log)
    assert allocations and reserved, path
    for address, order in allocations:
        start = int(address, 16)
        end = start + (4096 << int(order, 16))
        for base, size in reserved:
            assert end <= base or start >= base + size, f"Reserved allocation: {address}"

    init = re.search(r"\[Buddy init\] RAM \[(0x[0-9a-f]+), (0x[0-9a-f]+)\), frames (0x[0-9a-f]+)", log)
    assert init, path
    base, end, frames = (int(value, 16) for value in init.groups())
    assert end - base == args.ram * 1024 * 1024 and frames == (end - base) // 4096
    metadata = re.search(r"\[Buddy metadata\] address (0x[0-9a-f]+), bytes (0x[0-9a-f]+)", log)
    assert metadata, path
    metadata_base, metadata_bytes = (int(value, 16) for value in metadata.groups())
    metadata_span = (metadata_bytes + 4095) // 4096 * 4096
    assert metadata_base % 4096 == 0 and metadata_bytes == frames * 32, path
    assert base <= metadata_base and metadata_base + metadata_span <= end, path
    assert (metadata_base, metadata_span) in reserved, path
    if args.upload:
        assert "[Loader] allocator deferred" in log and "Boot magic validated." in log
        assert "Payload returned unexpectedly" not in log
    print(f"{mode}, {args.ram} MiB: startup, reservations, allocation and shell PASS")
    print(f"Log: {path}")


if __name__ == "__main__":
    main()
