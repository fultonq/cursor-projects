#!/usr/bin/env python3
"""Split dist archives into base64 text chunks for MCP-safe transfer."""
from __future__ import annotations

import base64
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "dist" / "chunks"
OUT.mkdir(parents=True, exist_ok=True)

FILES = {
    "zip": ROOT / "dist" / "ridgeway_auto_pro.zip",
    "tgz": ROOT / "dist" / "ridgeway_auto_pro.tar.gz",
}
market = ROOT / "data" / "market.dat"
if market.exists():
    FILES["market"] = market

# Clear previous chunk files
for old in OUT.iterdir():
    if old.is_file():
        old.unlink()

sums: list[str] = []
chunk_size = 180_000

for key, path in FILES.items():
    data = path.read_bytes()
    sums.append(f"{hashlib.sha256(data).hexdigest()}  {path.name}")
    b64 = base64.b64encode(data).decode("ascii")
    parts = [b64[i : i + chunk_size] for i in range(0, len(b64), chunk_size)]
    for i, part in enumerate(parts):
        (OUT / f"{key}_b64_{i:02d}.txt").write_text(part + "\n", encoding="utf-8")
    (OUT / f"{key}_b64_count.txt").write_text(f"{len(parts)}\n", encoding="utf-8")

(OUT / "SHA256SUMS").write_text("\n".join(sums) + "\n", encoding="utf-8")
(OUT / "MANIFEST.txt").write_text(
    "Reassemble: run scripts/reassemble_dist_chunks.py in the GitHub checkout.\n",
    encoding="utf-8",
)
print("wrote", sorted(p.name for p in OUT.iterdir()))
