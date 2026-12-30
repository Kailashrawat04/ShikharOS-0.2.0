"""Run the real allocator and RAM filesystem against in-process mock RAM."""
import os
import subprocess
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as td:
    exe = Path(td) / "host-tests"
    flags = ["-std=c17", "-Wall", "-Wextra", "-Werror", "-O1", "-fno-builtin",
             '-DARCH_NAME="host"', "-DHOST_TEST", "-Ikernel/include", "-Ithird_party/limine"]
    if os.getenv("SANITIZE"):
        flags.extend(["-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])
    subprocess.run([os.getenv("HOSTCC","cc"), *flags, "kernel/mm/frames.c","kernel/fs/ramfs.c",
                    "kernel/lib/runtime.c","tests/host.c","tests/disk.c","kernel/fs/home.c", "-o", str(exe)], check=True)
    subprocess.run([str(exe)],check=True)
