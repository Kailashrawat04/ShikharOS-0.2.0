"""Create a new ShikharOS data file without replacing an existing disk."""
from pathlib import Path
import argparse
import struct
import zlib

def header(seq=1, count=0, data=b""):
    prefix=struct.pack("<8sQIII", b"SHKHOME1", seq, len(data), count, zlib.crc32(data))
    return (prefix+struct.pack("<I",zlib.crc32(prefix))).ljust(512,b"\0")

def create(path):
    with path.open("xb") as f:
        f.write(b"SHIKHAR-DATA-v1".ljust(512,b"\0"))
        f.write(header())
        f.truncate(1048576)

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file",type=Path)
    create(parser.parse_args().file)
