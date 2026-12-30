"""Offline integrity check for bundled Limine dependencies."""
from pathlib import Path
from hashlib import sha256

for row in Path("third_party/SHA256SUMS").read_text().splitlines():
    expected, path = row.split(maxsplit=1)
    if sha256(Path(path).read_bytes()).hexdigest() != expected:
        raise SystemExit(f"Dependency changed: {path}")
print("Verified bundled dependencies")
