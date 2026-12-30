"""Exercise the guest's real PS/2 driver through QEMU's local monitor."""
import sys
import subprocess
import tempfile
import time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
import vm
import mkdisk
from storage import boot

def check(board):
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp)/"log"
        disk=Path(tmp)/"home.raw"
        mkdisk.create(disk)
        args = vm.command(board,vm.DEFAULT,tmp,disk=disk,network=True)
        args[args.index('stdio')]='file:'+str(log)
        args[args.index('none',args.index('-monitor'))]='stdio'
        vmproc=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL)
        def issue(s):
            vmproc.stdin.write((s+'\n').encode())
            vmproc.stdin.flush()
        def wait(s):
            for _ in range(1100):
                if log.exists() and s in log.read_bytes(): return
                time.sleep(.05)
            raise RuntimeError(f'Missing {s!r} in {log.read_bytes()[-300:]!r}')
        def key(name):
            issue("sendkey "+name+" 20")
            time.sleep(.11)
        def capture(name):
            target=Path("build")/(name+"-"+board+".png")
            if target.exists(): target.unlink()
            time.sleep(.4)
            issue("screendump "+str(target)+" -f png")
            for _ in range(60):
                if target.exists() and target.read_bytes().endswith(b"IEND\xaeB\x60\x82"):
                    return
                time.sleep(.05)
            raise RuntimeError("No complete screenshot for "+name)
        def type_line(s):
            for ch in s+'\n':
                key={' ':'spc','/':'slash','\n':'ret','-':'minus','.':'dot'}.get(ch,ch)
                issue('sendkey '+key+' 10')
                time.sleep(.033)
        try:
            wait(b'shikhar> ')
            type_line('info')
            wait(b'Bootloader: Limine')
            type_line('ls /')
            wait(b'hello.txt')
            type_line('cat /etc/os-release')
            wait(b'ID=shikharos')
            type_line('run demo')
            wait(b'counter: 3')
            wait(b'hello: resumed in ring 3')
            capture("console")
            type_line("cd")
            type_line("mkdir projects")
            type_line("mkdir documents")
            type_line("desktop")
            time.sleep(.6)
            key("n")
            type_line("welcome.txt")
            type_line("hello from shikhar")
            type_line("my first saved note")
            key("ctrl-s")
            capture("notes")
            key("esc")
            key("down")
            key("down")
            capture("desktop")
            key("3")
            key("t")
            capture("system")
            key("q")
            wait(b'Back in the shell')
            type_line("cat welcome.txt")
            wait(b'my first saved note')
            type_line("net")
            wait(b'ARP + DHCP offer verified')
        finally:
            if vmproc.poll() is None: issue('quit')
            vmproc.wait(timeout=5)
        boot(board,disk,[("cd",""),("cat welcome.txt","hello from shikhar\nmy first saved note"),
                         ("ls","projects/")],False,"desktop-restart")
        print(f"PASS {board}: PS/2, desktop, Ctrl+S, network and note after reboot",flush=True)

if __name__=='__main__':
    for board in ['bios','uefi']: check(board)
