"""QEMU board profiles for the same ISO. Optional private data image and restricted virtual LAN."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile

DEFAULT = Path(__file__).resolve().parents[1] / "build/ShikharOS.iso"
BOARDS = {
    "bios": ("x86_64", "pc", "qemu64", 256, None),
    "uefi": ("x86_64", "q35", "max", 512, ("OVMF/OVMF_CODE_4M.fd","OVMF/OVMF_VARS_4M.fd")),
    "arm64": ("aarch64","virt","cortex-a72",512,("AAVMF/AAVMF_CODE.fd","AAVMF/AAVMF_VARS.fd")),
    "riscv64": ("riscv64","virt","rv64",1024,("qemu-efi-riscv64/RISCV_VIRT_CODE.fd","qemu-efi-riscv64/RISCV_VIRT_VARS.fd"))
}

def command(board, iso, tmp, gui=False, ram=None, cpu=None, disk=None, network=False):
    import shutil
    arch, machine, proc, mem, fw = BOARDS[board]
    args = ["qemu-system-"+arch, "-machine", machine, "-cpu", cpu or proc,
            "-m", str(ram or mem), "-smp", "1", "-accel", "tcg", "-nic", "none",
            "-no-reboot", "-monitor", "none", "-serial", "stdio"]
    if os.getenv("QEMU_DATA_DIR"):
        args += ["-L",os.environ["QEMU_DATA_DIR"]]
    if not gui:
        args += ["-display","none"]
    if fw:
        base=Path(os.getenv("FW_ROOT","/usr/share"))
        code,template=[base / part for part in fw]
        variables=Path(tmp)/"vars.fd"
        shutil.copyfile(template,variables)
        args += ["-drive",f"if=pflash,format=raw,unit=0,file={code},readonly=on",
                 "-drive",f"if=pflash,format=raw,unit=1,file={variables}"]
    if arch=="x86_64":
        args += ["-cdrom",str(iso),"-boot","d"]
    else:
        args += ["-device","virtio-gpu-pci","-device","virtio-scsi-pci,id=scsi0",
                 "-drive",f"file={iso},format=raw,if=none,media=cdrom,readonly=on,id=cd0",
                 "-device","scsi-cd,drive=cd0,bus=scsi0.0,bootindex=1"]
    if disk or network:
        suffix="-pci,disable-modern=on" if arch=="x86_64" else "-device"
        if arch!="x86_64":
            args += ["-global","virtio-mmio.force-legacy=true"]
        if disk:
            path=Path(disk)
            if path.is_symlink() or not path.is_file() or path.stat().st_size!=1048576:
                raise ValueError("Expected a regular 1 MiB data file")
            filename=str(path.resolve()).replace(",",",,")
            args += ["-drive",f"if=none,id=home,format=raw,file={filename}",
                     "-device",f"virtio-blk{suffix},drive=home,serial=SHIKHAR-DATA"]
        if network:
            args += ["-netdev","user,id=isolated,restrict=on,ipv6=off",
                     "-device",f"virtio-net{suffix},netdev=isolated,mac=52:54:00:53:4b:01"]
    return args

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("board",nargs="?",default="bios",choices=BOARDS)
    p.add_argument("--iso",type=Path,default=DEFAULT)
    p.add_argument("--gui",action="store_true")
    p.add_argument("--home",action="store_true",help="use the persistent local data/home.raw file")
    p.add_argument("--network",action="store_true",help="enable restricted user-mode networking")
    args=p.parse_args()
    disk=None
    if args.home:
        import mkdisk
        disk=DEFAULT.parents[1]/"data/home.raw"
        disk.parent.mkdir(exist_ok=True)
        if not disk.exists(): mkdisk.create(disk)
    if not args.iso.is_file():
        p.error("Missing ISO. Extract the release archive or run make iso.")
    with tempfile.TemporaryDirectory() as temp:
        try:
            raise SystemExit(subprocess.call(command(args.board,args.iso,temp,args.gui,disk=disk,network=args.network)))
        except KeyboardInterrupt:
            pass
        except FileNotFoundError as e:
            p.error("Install the specified QEMU or firmware package: "+str(e))
