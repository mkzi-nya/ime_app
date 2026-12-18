"""Fetch pinned inputs into the disposable build directory."""

import hashlib, json, pathlib, subprocess
from pathlib import Path

cache = Path("build/deps")
cache.mkdir(exist_ok=True, parents=True)
for name, (url, expected) in json.loads(Path("scripts/deps.json").read_text()).items():
    target = cache / name
    if not target.exists():
        part = target.with_suffix(".part")
        subprocess.run(["curl", "-Lf", "--retry", "3", "-o", part, url], check=True)
        if hashlib.sha256(part.read_bytes()).hexdigest() != expected:
            raise SystemExit("Download failed checksum: " + name)
        part.replace(target)
    if hashlib.sha256(target.read_bytes()).hexdigest() != expected:
        raise SystemExit("Invalid cached file: " + str(target))
