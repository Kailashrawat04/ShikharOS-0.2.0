"""Test every reboot in a fresh QEMU process with a disposable disk."""
from boot import Guest, vm, PROMPT
import mkdisk
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempfile
import sys

def boot(board,disk,commands,network=False,label="storage"):
    with tempfile.TemporaryDirectory() as tmp:
        g=Guest(vm.command(board,vm.DEFAULT,tmp,disk=disk,network=network))
        try:
            g.wait_for(PROMPT,90)
            for cmd,expected in commands:
                out=g.command(cmd,expected)
                if not expected: assert not out,(cmd,out)
            g.proc.stdin.write(b'halt\r')
            g.wait_for(b'CPU halted.')
            assert b'event=panic' not in g.log and b'event=fault' not in g.log
        except Exception:
            print(board,g.log[-500:],flush=True)
            raise
        finally:
            g.close()
            logs=Path("build/test-logs")
            logs.mkdir(parents=True,exist_ok=True)
            (logs/f"{board}-{label}.log").write_bytes(g.log[g.log.find(b"SHIKHAR BOOT OK"):].replace(b'\r',b''))

def check(board):
    with tempfile.TemporaryDirectory() as tmp:
        disk=Path(tmp)/"data disk.raw"
        mkdisk.create(disk)
        # Deleting the first entry forces a child to reuse an earlier slot.
        boot(board,disk,[("disk","Generation: 1"),("cd",""),("touch old",""),
             ("mkdir notes",""),("rm old",""),("echo sunrise > notes/trip",""),
             ("echo second >> notes/trip",""),("touch blank",""),
             ("echo temporary > /tmp/tmp",""),("sync","Home is synced."),
             ("disk","Generation: 7"),("net test","ARP + DHCP offer verified"),("net","ARP: 10.0.2.2")],True,"write")
        boot(board,disk,[("disk","Generation: 7"),("cd",""),("cat notes/trip","sunrise\nsecond"),
             ("net","No virtual adapter"),("ls blank","/home/guest/blank"),("cat /tmp/tmp","File not found"),
             ("ls old","File not found"),("rm blank",""),("echo third >> notes/trip",""),
             ("disk","Generation: 9")],False,"restart")
        with disk.open("r+b") as f:
            f.seek(1024) # Generation 9 is in slot zero
            f.write(b"\xff")
        boot(board,disk,[("disk","recovered snapshot"),("disk","Generation: 8"),
             ("cd",""),("ls blank","File not found"),("cat notes/trip","sunrise\nsecond"),
             ("touch repaired",""),("disk","Generation: 9")],False,"recover")
        print(f"PASS {board}: reboots, directories, deletion, /tmp reset, CRC fallback and repair",flush=True)

def bad_media():
    with tempfile.TemporaryDirectory() as tmp:
        disk=Path(tmp)/'test.raw'
        escape=b'/home/guest/../etc/hostname'
        payload=bytes([0,len(escape),1,0])+escape+b'x'
        for name,content,expected in [
            ('foreign',b'UNRELATED','unrecognized disk'),
            ('invalid',b"SHIKHAR-DATA-v1".ljust(512,b"\0")+mkdisk.header(2,1,payload)+payload,'no valid snapshot')]:
            raw=content.ljust(1048576,b"\0")
            disk.write_bytes(raw)
            boot('bios',disk,[('disk',expected),('cd',''),('echo safe > test',''),
                 ('cat /etc/hostname','shikhar'),('sync','RAM only')],False,name)
            assert disk.read_bytes()==raw
            try: mkdisk.create(disk)
            except FileExistsError: pass
            else: raise AssertionError('overwrote existing disk')
        print("PASS unknown media and CRC-valid traversal disk remain byte-identical",flush=True)

if __name__=="__main__":
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(check,sys.argv[1:] or vm.BOARDS))
    bad_media()
