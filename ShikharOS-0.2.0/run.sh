#!/bin/sh
set -eu
cd "$(dirname "$0")"
img=release/ShikharOS.iso
if test -f build/ShikharOS.iso; then img=build/ShikharOS.iso; fi
test -f "$img" || { echo "Build with make first or extract the full release ZIP"; exit 1; }
command -v qemu-system-x86_64 >/dev/null || { echo "Install QEMU system emulation for x86 first."; exit 1; }
gui=no
lan=yes
home=yes
for opt in "$@"; do
  case "$opt" in
    --gui) gui=yes ;;
    --offline) lan=no ;;
    --live) home=no ;;
    *) echo "Usage: sh run.sh [--gui] [--offline] [--live]"; exit 2 ;;
  esac
done
set -- -name ShikharOS -machine pc -cpu qemu64 -accel tcg -m 256 -smp 1 \
  -boot d -cdrom "$img" -nic none -monitor none -no-reboot
if test "$home" = yes; then
  umask 077
  if test -L data || test -L data/home.raw; then echo "Use a regular data folder and disk file."; exit 1; fi
  mkdir -p data
  if ! test -e data/home.raw; then
    if test -f release/empty.raw; then
      (set -C; cat release/empty.raw >data/home.raw)
    else
      python3 scripts/mkdisk.py data/home.raw
    fi
  fi
  if ! test -f data/home.raw || ! test "$(wc -c <data/home.raw)" -eq 1048576; then
    echo "Unexpected data/home.raw file. It has been left untouched."; exit 1
  fi
  set -- "$@" -drive if=none,id=home,format=raw,file=data/home.raw \
    -device virtio-blk-pci,disable-modern=on,drive=home,serial=SHIKHAR-DATA
fi
if test "$lan" = yes; then
  set -- "$@" -netdev user,id=isolated,restrict=on,ipv6=off \
    -device virtio-net-pci,disable-modern=on,netdev=isolated,mac=52:54:00:53:4b:01
fi
if test "$gui" = yes; then
  set -- "$@" -serial none
else
  echo "Serial console. Use sh run.sh --gui for the desktop. Press Ctrl+C to quit."
  set -- "$@" -display none -serial stdio
fi
if printenv QEMU_DATA_DIR >/dev/null; then
  set -- -L "$QEMU_DATA_DIR" "$@"
fi
exec qemu-system-x86_64 "$@"
