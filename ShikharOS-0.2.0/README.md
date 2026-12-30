# ShikharOS 0.2.0

ShikharOS is an experimental operating system built in freestanding C17 and assembly. One Limine ISO contains separate kernels for x86-64, ARM64 and RISC-V 64. Files, Notes and the shell share a small persistent home directory. The x86-64 edition also runs four embedded ELF programs in ring 3.

![ShikharOS Files captured during the keyboard test](docs/desktop-bios.png)

## Start here

**Windows** — Extract the full ZIP into a writable folder. Install [QEMU for 64-bit Windows](https://www.qemu.org/download/#windows) if needed. Double-click **Run-Windows.cmd**, click inside the VM, type **desktop** and press Enter. The launcher uses Windows PowerShell to create the data file once. No separate Python install is needed.

**Linux** — Install QEMU with your package manager. On Debian or Ubuntu run these commands from the extracted folder.

~~~
sudo apt update
sudo apt install qemu-system-x86 qemu-system-gui
sh run.sh --gui
~~~

**macOS** — Install QEMU with Homebrew using `brew install qemu` and try `sh run.sh --gui`. We tested on Linux with QEMU 10.0.13. Native Windows and macOS runs remain unverified.

For a terminal session on Linux or macOS use `sh run.sh`. Press Ctrl+C to quit. Use the graphical VM window for `desktop`. Use `--offline` to omit the virtual adapter and `--live` on the shell launcher to omit the data disk. Windows also accepts `Run-Windows.cmd --offline`. Both launchers prefer `build/ShikharOS.iso` when present and fall back to `release/ShikharOS.iso`.

**Use a VM only.** The project has no hardware installer. Leave physical disks, boot settings and your existing OS alone.

## Desktop controls

The graphical workspace uses the keyboard. Click inside the QEMU window to focus it. Type `desktop` at the shell prompt to open Files. The screenshots show files created by the test harness. A new disk starts empty.

| Keys | Action |
| --- | --- |
| Up / Down or k / j | Select an item in Files |
| Enter | Open the selected folder or text file |
| N | Name a file, press Enter and start typing |
| Ctrl+S | Write the whole note and display the result |
| Esc | Return to Files or go up. A second Esc confirms discarding unsaved edits |
| 2 | Open the home scratchpad `notes.txt` |
| 3 then T | Show system status and check the virtual LAN |
| 1 or Q | Go to Files or the shell when outside text input |

Notes supports printable ASCII, Enter for line breaks and Backspace at the end. The view follows the last line. The desktop requires a 32-bit framebuffer of at least 640×480. No mouse or window compositor is present.

![The notes editor after a successful save](docs/notes-bios.png)

## Verify a save

Run the following lines at the shell prompt. `cd` with no argument enters `/home/guest`. The `disk` result should show `persistent`. Changes there are committed automatically. `/tmp` clears at each boot.

~~~
disk
cd
mkdir notes
echo Hello from ShikharOS > notes/demo
echo Second line >> notes/demo
cat notes/demo
net test
halt
~~~

After the halt message close QEMU. Reopen the same launcher and run `cat /home/guest/notes/demo`. You should see both lines. `sync` reports whether the latest home changes have been committed. A disk error can leave the latest changes only in RAM. If that happens, copy out important text before stopping the VM.

### Where the data lives

- The launcher initializes `data/home.raw` from `release/empty.raw` only when the file is missing. Your personal file is separate from the ISO and excluded from Git. Opening the ISO alone gives a temporary session.
- With QEMU closed, copy `data/home.raw` somewhere safe to back it up. To restore, preserve the current file under a different name and put the backup in `data/home.raw`. Keep only one guest open per file. Extracting a fresh release to another folder starts with an empty home until you copy your data across.
- Two alternating snapshots allow recovery of the previous saved state after detected corruption. They share one virtual disk. Deletion can leave earlier bytes recoverable. Keep separate backups and avoid secrets since the file is unencrypted.
- The 1 MiB disk stores up to 64 home entries, including directories. File contents are limited to 4,095 bytes and absolute paths to 127 bytes. The shared table holds 96 entries including system files and temporary entries. Use simple filenames without spaces.
- `net test` sends a DHCP discovery and an ARP request to the restricted QEMU LAN. A positive reply shows an offered address and the gateway MAC. No lease, internet access, DNS, TCP or browser is implemented. There are no port forwards.

## Additional x86-64 commands

| Command | What to observe |
| --- | --- |
| `ls /usr/bin` | Four linked-in program names |
| `run /usr/bin/hello` | A C program enters user mode and prints a message |
| `run demo` | Hello and counter each give the other a turn |
| `run preempt` | The timer runs the counter while the compute program does CPU work without explicit yields |
| `run isolation` | A bad buffer is rejected, an intentional invalid instruction stops that task and the counter still reaches 3 |

Use the arrow keys for recent commands, Ctrl+U to erase the line or Ctrl+L to clear the screen. The monitor accepts up to 127 printable ASCII bytes. No pipes, quoting, wildcard expansion or arbitrary executable loading are implemented. `halt` stops the guest CPU. Close QEMU to end the session.

## Guest compatibility

The profile names below work with `python3 scripts/vm.py PROFILE --iso release/ShikharOS.iso --home --network` on a Linux system that has the indicated emulator and firmware. Omit the two final flags for a diskless and offline run. The command defaults to the serial console. The firmware variable store is copied to a temporary directory for each UEFI run.

| Profile | Machine and firmware | Input | User programs |
| --- | --- | --- | --- |
| bios | x86-64 PC with SeaBIOS | PS/2 keyboard and COM1 | Four built-in ELF files |
| uefi | x86-64 Q35 with OVMF | PS/2 keyboard and COM1 | Four built-in ELF files |
| arm64 | QEMU virt with AAVMF | PL011 serial | Kernel monitor only |
| riscv64 | QEMU virt with OpenSBI and EDK II | SBI serial | Kernel monitor only |

For ARM64 and RISC-V use the specified virtual boards. Serial input is mandatory on those profiles. There is no claim of compatibility with arbitrary firmware, phones, SBCs, Apple hardware, laptop devices or Secure Boot. See [validation evidence](docs/VALIDATION.md).

## Relationship to Arch Linux

ShikharOS follows a minimal, terminal-first approach. It uses familiar Unix paths such as `/etc/os-release`, `/usr/bin`, `/home/guest`, `/var/log`, `/proc` and `/tmp`. It has its own kernel, program loader and system calls. It does **not** run Linux binaries, Arch packages, pacman, systemd or a POSIX shell. The file layout is an interface convention. The machine code and application interfaces have to match the OS separately.

One CPU is active. The allocator tracks up to 16 GiB across 512 usable extents. There is no USB input stack, physical storage support, package manager, production security guarantee or multi-user login. Keep this build in QEMU.

## Build from source

Use Linux or WSL 2 with a case-sensitive project directory. The release was built with Clang and LLD 19 on Debian 13. Dependencies for a Debian-based build host are below. GNU Make and a native C compiler build the Limine ISO helper. Clang cross-compiles the three guest targets. No target libc, Docker or cloud credentials are required.

```bash
sudo apt update
sudo apt install build-essential clang lld xorriso python3 qemu-system-x86 ovmf
make -j4
sh run.sh --gui
```

For a diskless serial session use `make run`. The build creates `build/ShikharOS.iso` and three unstripped ELF kernels with debugging information. The vendored bootloader files allow an offline build after the host toolchain is installed. `make clean` removes only the local build directory.

| Developer check | Purpose |
| --- | --- |
| `make check` | Verify bundled dependency hashes and run host allocator and filesystem checks |
| `make test` | Build and run x86-64 BIOS shell integration tests |
| `make keyboard` | Send PS/2 keystrokes and capture the BIOS and UEFI displays |
| `make storage` | Reboot four guests, verify saved files, test corruption recovery and probe the restricted LAN |
| `make negative` | Build diagnostic ISOs separately and verify halts with QEMU |
| `make matrix` | Run the four core profiles |
| `python3 tests/profiles.py` | Run four additional CPU and RAM combinations |

For the complete matrix on Debian 13 install `qemu-system-arm qemu-system-riscv qemu-efi-aarch64 qemu-efi-riscv64 opensbi`. Other distributions may use different firmware names. The expected paths are listed in `scripts/vm.py`. A GitHub Actions workflow is included for x86-64 checks, but it has only been exercised as local build and test commands.

## Source guide

| Location | Responsibility |
| --- | --- |
| `boot/` | Limine configuration and kernel linker script |
| `kernel/boot/` and `kernel/mm/` | Boot validation, frame tracking and allocator self-test |
| `kernel/arch/` | Serial ports, exceptions, CPU entry code, x86-64 timer and tasks |
| `kernel/drivers/` | Serial console, framebuffer and Virtio block and network transports |
| `kernel/fs/` and `kernel/monitor/` | Filesystem, recovery and command parser |
| `kernel/ui/` and `kernel/net/` | Keyboard workspace and restricted LAN probes |
| `user/` | C applications, their linker script and the small system call interface |
| `scripts/` and `tests/` | ISO packaging, host checks and QEMU tests |
| `third_party/` | Boot dependencies, notices and checksums |
| `docs/design/` | Original design and the 32-item roadmap. These planning documents predate the code |

Read [implementation details](docs/IMPLEMENTATION.md) for the boundary between implemented features and planned work. [Third-party notices](third_party/README.md) accompany the bootloader and font.
