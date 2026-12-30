#!/usr/bin/env python3
"""Exercise the actual ISO using QEMU's serial port. Run from the repo root."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import selectors
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import vm

ARCHES = {'bios':'x86-64','uefi':'x86-64','arm64':'aarch64','riscv64':'riscv64'}
PROMPT = b'shikhar> '


class Guest:
    def __init__(self, args):
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, bufsize=0)
        self.selector = selectors.DefaultSelector()
        self.selector.register(self.proc.stdout, selectors.EVENT_READ)
        self.log = b''

    def wait_for(self, token, timeout=12):
        deadline = time.monotonic() + timeout
        start = len(self.log)
        while token not in self.log[start:]:
            if not self.selector.select(max(0, deadline-time.monotonic())):
                raise AssertionError(f"Timed out waiting for {token!r}")
            data = os.read(self.proc.stdout.fileno(), 4096)
            if not data:
                raise AssertionError("VM exited before expected response")
            self.log += data
        return self.log[start:].replace(b'\r', b'').decode(errors='replace')

    def command(self, text, expected=None):
        self.proc.stdin.write(text.encode()+b'\r')
        msg = self.wait_for(PROMPT)
        lines = msg.split('\n')
        response = '\n'.join(lines[1:-1])
        if expected is not None and expected not in response:
            raise AssertionError(f'{text!r}: expected {expected!r}, received {msg!r}')
        return response

    def close(self):
        self.proc.terminate()
        try:
            self.proc.wait(timeout=4)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.selector.close()


def check(guest, board):
    boot = guest.wait_for(PROMPT, 70)
    firmware = 'BIOS' if board=='bios' else 'UEFI'
    assert boot.count("SHIKHAR BOOT OK")==1
    assert f'arch={ARCHES[board]} firmware={firmware}' in boot
    assert 'stage=mm event=selftest result=ok' in boot
    cmd = guest.command
    cmd('help','Built-in commands')
    cmd('uname -m',ARCHES[board])
    cmd('uname -a','ShikharOS shikhar')
    cmd('info',firmware)
    cmd('ls','hello.txt')
    cmd('cat /hello.txt','Hello from ShikharOS!')
    cmd('cat /etc/os-release','ID=shikharos')
    cmd('cat /proc/cpuinfo',ARCHES[board])
    cmd('cat /var/log/boot.log','event=entry')
    cmd('cat /missing','File not found')
    cmd('wrongcmd','Unknown command')
    cmd('echo correct','correct')
    cmd('echo typx\x7fo','typo')
    cmd('echo '+'a'*122,'a'*122)
    cmd('echo '+'b'*123,'Line too long')
    cmd('help','Built-in commands')
    cmd('echo no > /etc/hostname','Read-only path')
    cmd('cat /etc/hostname','shikhar')
    cmd('cd')
    cmd('pwd','/home/guest')
    cmd('mkdir demo')
    cmd('cd demo')
    cmd('pwd','/home/guest/demo')
    before = cmd('mem','MemFree:')
    cmd('touch msg')
    cmd('echo first > msg')
    cmd('echo second >> msg')
    cmd('cat ./msg','first\nsecond')
    cmd('cat ../demo/msg','first\nsecond')
    cmd('echo no > ../../../../etc/hostname','Read-only path')
    cmd('rm .','Directory in use')
    after = cmd('cat /proc/meminfo','MemFree:')
    def free(s): return int(re.search(r'MemFree:\s*(\d+)',s)[1])
    assert free(before)-free(after)==4
    cmd('cd ..')
    cmd('rm demo','Directory not empty')
    cmd('rm demo/msg')
    cmd('rm demo')
    assert before==cmd('mem')
    cmd('selftest','PASS:')
    cmd('history','selftest')
    if board in ('bios','uefi'):
        assert 'stage=timer event=pit result=ok' in boot
        cmd('ls /usr/bin','counter')
        cmd('run /usr/bin/hello','hello: resumed in ring 3')
        demo=cmd('run demo','counter: 3')
        assert 'hello: resumed in ring 3' in demo
        isolation=cmd('run isolation','stopped on user exception 6')
        assert 'Invalid buffer rejected' in isolation and 'counter: 3' in isolation
        preempt=cmd('run preempt','compute: done')
        assert preempt.index('counter: 1') < preempt.index('compute: done')
        assert before==cmd('mem')
    else:
        cmd('run hello','Unknown command')

    cmd('echo recalled','recalled')
    cmd('\x1b[A','recalled')
    cmd('clear')
    cmd('echo finished','finished')
    assert b'event=panic' not in guest.log and b'event=fault' not in guest.log


def run(board, image, output, ram=None, cpu=None, suffix=''):
    name=f'{board}-shell{suffix}'
    with tempfile.TemporaryDirectory() as tmp:
        args=vm.command(board,image,tmp,ram=ram,cpu=cpu)
        guest=Guest(args)
        try:
            check(guest,board)
            print(f'PASS {name}',flush=True)
        except Exception:
            print(f'FAIL {name}: {guest.log[-450:]!r}',flush=True)
            raise
        finally:
            guest.close()
            output.mkdir(parents=True,exist_ok=True)
            text=guest.log.replace(b'\r',b'')
            pos=text.find(b'SHIKHAR BOOT OK')
            if pos<0: pos=text.find(b'stage=boot event=panic')
            if pos>=0: text=text[pos:]
            text=re.sub(rb'\x1b\[[0-9;=]*[A-Za-z]',b'',text)
            (output/(name+'.log')).write_bytes(text.replace(b'\x08',b'<BS>'))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--iso',type=Path,default=vm.DEFAULT)
    parser.add_argument('--output',type=Path,default=Path('build/test-logs'))
    parser.add_argument('boards',nargs='+',choices=ARCHES)
    options=parser.parse_args()
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda board: run(board,options.iso,options.output),options.boards))
