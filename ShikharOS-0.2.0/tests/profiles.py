"""Additional emulated CPU and RAM combinations for compatibility checks."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from boot import run, vm

PROFILES = [("bios",128,"Opteron_G3"), ("bios",1024,"Nehalem"),
            ("uefi",1024,"qemu64"), ("arm64",1024,"cortex-a57")]

def exercise(profile):
    board,ram,cpu=profile
    run(board,vm.DEFAULT,Path('build/test-logs'),ram=ram,cpu=cpu,suffix=f'-{cpu}-{ram}')

if __name__=='__main__':
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(exercise,PROFILES))
