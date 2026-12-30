# Release validation

**ShikharOS 0.2.0 · 30 December 2026**  
Tests ran with QEMU 10.0.13 under Linux x86-64, using software CPU emulation and one virtual CPU. The kernels were built with Clang and LLD 19.1.7. All eight guest profiles below booted the same ISO and completed the serial command suite. The serial suite uses no disk or network adapter. Separate device tests below use disposable data files and restricted networking.

| Guest board | Emulated CPU | RAM | Firmware | Serial suite |
| --- | --- | --- | --- | --- |
| PC | qemu64 | 256 MiB | SeaBIOS | Pass |
| PC | Opteron_G3 | 128 MiB | SeaBIOS | Pass |
| PC | Nehalem | 1,024 MiB | SeaBIOS | Pass |
| Q35 | max | 512 MiB | OVMF | Pass |
| Q35 | qemu64 | 1,024 MiB | OVMF | Pass |
| ARM virt | Cortex-A72 | 512 MiB | AAVMF | Pass |
| ARM virt | Cortex-A57 | 1,024 MiB | AAVMF | Pass |
| RISC-V virt | rv64 | 1,024 MiB | OpenSBI and EDK II | Pass |

## Persistent home and device tests

| Guest | Save and cold restart | Corrupt latest payload and restore previous | DHCP offer and ARP | Desktop save and reboot |
| --- | --- | --- | --- | --- |
| x86 PC BIOS | Pass | Pass | Pass | Pass |
| x86 Q35 UEFI | Pass | Pass | Pass | Pass |
| ARM64 virt | Pass | Pass | Pass | Untested |
| RISC-V virt | Pass | Pass | Pass | Untested |

Each profile used three independent QEMU processes. The first created a nested file and appended a second line. The second verified its contents, checked that temporary data disappeared, deleted a file and wrote generation 9. The harness changed a byte of the latest payload in that disposable disk. The third boot recovered generation 8 and successfully committed a repair. Two additional BIOS tests left a foreign disk and a correctly checksummed path traversal record byte-identical.

The desktop suite uses actual PS/2 scan codes to create and save a two-line note, runs the network probes in System, returns to the shell, then verifies the saved text in a new VM. The images in this directory are direct QEMU captures. Host block mocks inject a single error at each payload and header write, flush and readback step. The test compares every byte of the previously active slot and exercises retry with the mock restored. These are controlled failure simulations, not physical power-loss tests.

## Other checks

- The serial tests check the architecture and firmware strings, allocator self-test, command output, input editing, overflow rejection, read-only paths, directory traversal, scratch-file writes, append behavior and page reclamation. Command history is exercised after an error.
- All x86 profiles run the packaged user programs. The harness checks the timer, resumed execution, rejected invalid buffer, stopped user exception, progress by the second program and the free memory count. The task order can vary from one boot to the next.
- Two additional PC and Q35 runs send virtual keyboard scan codes. The files console-bios.png and console-uefi.png are unedited guest framebuffer captures from those tests.
- Three cold boots of a diagnostic image each emitted the success marker once and stopped before the prompt. A separate null memory-map test halted without the marker. An invalid instruction test reported exception 6 and the PC. The QEMU monitor reported HLT=1 for each of these five runs.
- Host tests exercise unaligned, overlapping and oversized memory maps, exhaustion, repeated frees, path normalization, read-only directories, file size limits and table exhaustion. The tests passed normally and with AddressSanitizer and UndefinedBehaviorSanitizer. The host environment prevented LeakSanitizer from operating, so leak detection was disabled for the sanitizer run. The page accounting checks ran independently.

The release/test-logs directory contains the captured serial transcripts. The harness strips firmware console noise, escape sequences and carriage returns. Separate diagnostic images are rebuilt by the failure tests and excluded from the release.

## Scope of the evidence

The tests do not certify native Windows or macOS launch behavior, Secure Boot, a specific laptop, real graphics devices, physical disk reliability, Linux ABI compatibility or production readiness. The VM configurations are precise test targets. ARM64 and RISC-V require serial input, and their kernel monitors poll while idle. The included CI configuration has not been run on GitHub.
