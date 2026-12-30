# Implementation notes

## Boot path

Limine selects a separate ELF using its ARCH macro. All kernels request boot protocol base revision 6. Firmware enters a high-half kernel, with the original direct map and boot stack retained. Each port sets up its early console and exception vectors before the page allocator writes into RAM. The serial channel remains available when a compatible 32-bit RGB framebuffer is absent.

The kernel accepts only whole 4 KiB frames in usable regions. It excludes physical frame zero, rejects overflow and overlap, and leaves bootloader memory reserved. The bitmap uses compact indices across ranges. Untracked high memory remains unused. Startup writes distinct test patterns into two frames and returns both before starting the monitor.

## How an x86-64 user program runs

1. The user build links each program separately. The assembler embeds those ELF64 files in the kernel read-only segment. The loader accepts just the bundled files and expects one small read-execute segment at 0x400000.
2. Each task receives six frames. Four contain paging structures, one holds code and one supplies the writable stack. The stack is non-executable when NX is available. Supervisor-only kernel mappings remain in the upper half.
3. An interrupt return enters ring 3. A task can request console output, yield or exit through interrupt 0x80. RAX selects calls 1, 2 and 3 respectively. For output, RDI carries the buffer address and RSI the byte count. A write must lie inside one of the task's two mapped pages. Errors return -1.
4. A dedicated kernel interrupt stack receives exceptions, timer interrupts and system calls. The entry stub restores the kernel page table and hands a saved register frame to the scheduler. The scheduler alternates up to two tasks. The PIT requests approximately 200 ticks per second when the PIC is routed successfully. A host with no working timer falls back to polling and cooperative dispatch. The preemption test specifically requires timer delivery.
5. A user exception ends the affected task. Released pages are cleared. A kernel exception logs its vector, instruction address and error value before halting. The monitor remains privileged.

The task budgets are for the demonstration programs only. There is no arbitrary application loader, filesystem system call API, multi-core scheduler or security audit. ARM64 and RISC-V use their own exception vectors and polled serial consoles. They do not yet have this user-mode runtime.

## Storage and display flow

```mermaid
flowchart TD
  B[Limine] --> K[Kernel and frame allocator]
  K --> V{Virtio transport}
  V -->|x86-64| P[PCI I/O]
  V -->|ARM64 or RISC-V| M[MMIO]
  P --> D{Valid home snapshot?}
  M --> D
  D -->|Yes| H[Restore home into RAM]
  D -->|No| L[Temporary home]
  H --> F[Shared file table]
  L --> F
  F --> S[Shell]
  F --> G[Files and Notes]
  S --> W{Save in mounted home?}
  G --> W
  W -->|Yes| C[Commit inactive slot]
  W -->|No| R[Keep in RAM]
```

The disk driver supports a single legacy Virtio block device advertising flush and exactly 2,048 sectors of 512 bytes. The PC port uses bus 0, function 0 and I/O BAR 0. The two virt boards map the QEMU Virtio MMIO aperture. Rings live in the kernel image. The driver translates image addresses using Limine's executable address response. Descriptors are published with barriers and completions are polled with a bounded wait. The kernel has no physical disk or partition discovery.

| Data location | Meaning |
| --- | --- |
| Sector 0 | ASCII SHIKHAR-DATA-v1 followed by zeros. Never written by the kernel |
| Sectors 1 and 1024 | Alternate 512-byte SHKHOME1 headers |
| Sectors 2 and 1025 onward | Respective snapshot payloads |
| Header fields | Eight magic bytes, 64-bit generation, then 32-bit length, record count, payload CRC32 and CRC32 of the first 28 header bytes, all little endian |
| Record | One-byte directory flag, one-byte path length, two-byte text length, absolute path bytes, then ASCII file bytes |

The writer sorts entries by path length so parents always appear first. It writes the inactive payload, flushes and compares the readback before publishing its header. It then flushes and reads the header back. An empty home needs only a new header. A reported write failure leaves the RAM change visible and marks the store unsaved. The block driver goes offline on a failed request or timeout. A retry will only work if the device is still available.

At mount, the kernel tries the newest valid header first. It checks record lengths, CRCs, path components, parent order and duplicates before creating any files. A damaged newest payload falls back to the previous valid snapshot. Unknown signatures and invalid trees leave the disk untouched. Checksums detect accidental damage. They provide no authentication, encryption or independent backup. There is no automatic OS image rollback.

The workspace runs in kernel mode on the framebuffer with the same file operations as the shell. Files is scoped to the guest home folder. Notes is an append and backspace editor. System reads live memory, firmware, snapshot generation and the last network probe. The wallpaper, icons and window decorations are rendered by the C code in `kernel/ui/desktop.c`. The desktop tests use x86 PS/2 input.

## Restricted virtual LAN

`kernel/net/link.c` sends an Ethernet broadcast, constructs an IPv4 and UDP envelope for DHCP discovery, and checks incoming offers against the request ID and guest MAC. It also sends an ARP request for the QEMU gateway using the test client's fixed address. The virtual NIC has independent transmit and receive queues. The launchers use `restrict=on` without forwards. The diagnostics exercise real packet input and output. They do not configure an IP lease or offer sockets.

## Scope of the original 32-item plan

The original design in `docs/design` predates this release. OS-level work includes structured boot events and integration tests (27 and 30), a responsive framebuffer layout and an empty folder view (11 and 12), plus local recovery of saved data related to 26 and 31. The snapshots do not replace scheduled backups or automated software deployment rollback. The catalog, browser UI, Redis, authentication, API services, queues, tracing and latency objectives are separate future application work. No such services are required at boot.

## Technical references

- [OASIS Virtio 1.2, legacy interface and device sections](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
- [QEMU invocation and restricted networking](https://www.qemu.org/docs/master/system/invocation.html)
- [Limine boot protocol](https://github.com/limine-bootloader/limine-protocol)
