"""Build separate diagnostic images. Inspect serial output and CPU halt state."""
import json
import re
import subprocess
import tempfile
import time
from pathlib import Path
from boot import vm


def check(variant, image, number):
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "console.txt"
        args = vm.command("bios", image, tmp)
        args[args.index("stdio")] = "file:" + str(log)
        args += ["-qmp", "stdio"]
        proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            expect = {"bad-map": b"reason=memory_map", "fault": b"vector=6 pc=",
                      "first": b"event=entry result=ok"}[variant]
            for _ in range(300):
                if log.exists() and expect in log.read_bytes():
                    break
                if proc.poll() is not None:
                    raise AssertionError("Unexpected VM exit")
                time.sleep(.05)
            time.sleep(.2)
            calls = [{"execute":"qmp_capabilities"},
                     {"execute":"human-monitor-command","arguments":{"command-line":"info registers"}},
                     {"execute":"quit"}]
            out,_ = proc.communicate(b"".join(json.dumps(c).encode()+b"\n" for c in calls),timeout=8)
            assert b"HLT=1" in out, out[:500]
            text = log.read_bytes().replace(b"\r",b"")
            assert expect in text and b"shikhar> " not in text, text
            assert text.count(b"SHIKHAR BOOT OK")==int(variant!="bad-map")
            if variant=="fault":
                assert re.search(rb"vector=6 pc=0x[0-9a-f]{16} error=0x[0-9a-f]{16}",text)
            name = f"bios-{variant}-{number}"
            Path("build/test-logs").mkdir(parents=True,exist_ok=True)
            Path(f"build/test-logs/{name}.log").write_bytes(text)
            print(f"PASS {name}, HLT=1",flush=True)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__ == "__main__":
    for case,flag in [("first","TEST_FIRST_BOOT"),("bad-map","TEST_BAD_MAP"),("fault","TEST_FAULT")]:
        build=Path("build")/case
        subprocess.run(["make","-j4",f"BUILD={build}",f"EXTRA_CFLAGS=-D{flag}","iso"],check=True)
        for i in range(3 if case=="first" else 1):
            check(case,build/"ShikharOS.iso",i+1)
