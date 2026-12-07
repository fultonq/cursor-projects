#!/usr/bin/env python3
"""Rebuild dist archives from base64 chunk files."""
from __future__ import annotations

import base64
import hashlib
import sys
from pathlib import Path

# Usage: reassemble_dist_chunks.py [chunks_dir] [project_root]
chunks = Path(sys.argv[1] if len(sys.argv) > 1 else "dist/chunks")
project = Path(sys.argv[2] if len(sys.argv) > 2 else ".")

mapping = {
    "zip": project / "dist" / "ridgeway_auto_pro.zip",
    "tgz": project / "dist" / "ridgeway_auto_pro.tar.gz",
    "market": project / "data" / "market.dat",
}

for key, dest in mapping.items():
    count_p = chunks / f"{key}_b64_count.txt"
    if not count_p.exists():
        continue
    n = int(count_p.read_text(encoding="utf-8").strip())
    b64 = "".join(
        (chunks / f"{key}_b64_{i:02d}.txt").read_text(encoding="utf-8").strip()
        for i in range(n)
    )
    data = base64.b64decode(b64)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    digest = hashlib.sha256(data).hexdigest()
    print(f"{key}: {dest} ({len(data)} bytes) sha256={digest}")
