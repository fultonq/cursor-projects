#!/usr/bin/env bash
# Bootstrap Ridgeway Auto Pro on Windows 11 Pro WSL2 Ubuntu (+ WSLg).
set -euo pipefail

echo "==> Ridgeway bootstrap (WSL/Ubuntu $(uname -m))"

if grep -qi microsoft /proc/version 2>/dev/null; then
  echo "Detected WSL"
else
  echo "Note: not clearly WSL; continuing with Ubuntu/Debian packages"
fi

echo "==> Installing build deps"
sudo apt-get update -qq
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
  build-essential pkg-config \
  libsdl2-dev libsdl2-ttf-dev \
  fonts-dejavu-core python3

echo "==> Display check (WSLg on Win11 provides WAYLAND_DISPLAY/DISPLAY)"
if [ -n "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ]; then
  echo "Display vars OK (DISPLAY=${DISPLAY:-} WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-})"
else
  echo "WARNING: No DISPLAY/WAYLAND_DISPLAY."
  echo "  Win11: install WSLg updates, or use an X server (VcXsrv/X410)."
  echo "  Headless tests still work: make test-shop"
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
echo "==> Building Ridgeway in ${ROOT}"
make -C "${ROOT}" ridgeway test-shop

echo
echo "OK. Run:"
echo "  make ridgeway && ./ridgeway --config shop/shop.conf.example"
echo
echo "If the window fails to open under WSL:"
echo "  echo \$DISPLAY \$WAYLAND_DISPLAY"
echo "  # WSLg should set these automatically on Win11"
