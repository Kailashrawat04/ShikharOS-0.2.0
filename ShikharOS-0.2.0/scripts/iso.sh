#!/bin/sh
set -eu
out=$1
root=$out/iso-root
lim=third_party/limine
mkdir -p "$root/boot/limine" "$root/EFI/BOOT" "$root/licenses"
cp "$out"/x86-64.elf "$out"/aarch64.elf "$out"/riscv64.elf "$root/boot/"
cp boot/limine.conf "$root/boot/limine/"
cp "$lim"/limine-bios.sys "$lim"/limine-bios-cd.bin "$lim"/limine-uefi-cd.bin "$root/boot/limine/"
cp "$lim"/BOOT*.EFI "$root/EFI/BOOT/"
cp "$lim"/LICENSE "$lim"/3RDPARTY.md "$lim"/PROTLICENSE third_party/FONT-LICENSE "$root/licenses/"
xorriso -as mkisofs -quiet -R -J -V SHIKHAR_OS \
    -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image \
    --protective-msdos-label "$root" -o "$out/ShikharOS.iso"
"$out/limine" bios-install "$out/ShikharOS.iso"
