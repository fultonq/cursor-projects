#!/usr/bin/env bash
# Bootstrap Ridgeway Auto Pro on macOS (Apple Silicon M-series or Intel).
set -euo pipefail

echo "==> Ridgeway bootstrap (macOS $(uname -m))"

if ! command -v brew >/dev/null 2>&1; then
  echo "Homebrew is required: https://brew.sh"
  echo "Install, then re-run this script."
  exit 1
fi

# Apple Silicon uses /opt/homebrew; Intel uses /usr/local
BREW_PREFIX="$(brew --prefix)"
export PATH="${BREW_PREFIX}/bin:${PATH}"
export PKG_CONFIG_PATH="${BREW_PREFIX}/lib/pkgconfig:${PKG_CONFIG_PATH:-}"

echo "==> Installing SDL2 toolchain via Homebrew"
brew install pkg-config sdl2 sdl2_ttf python3 font-dejavu 2>/dev/null || \
  brew install pkg-config sdl2 sdl2_ttf python3

# font-dejavu cask/formula names vary; also try fonts
brew list --cask font-dejavu-sans 2>/dev/null || \
  brew install --cask font-dejavu-sans 2>/dev/null || true

echo "==> Building Ridgeway"
make -C "$(cd "$(dirname "$0")/.." && pwd)" ridgeway test-shop

echo
echo "OK. Run:"
echo "  export PKG_CONFIG_PATH=\"${BREW_PREFIX}/lib/pkgconfig:\${PKG_CONFIG_PATH}\""
echo "  make ridgeway && ./ridgeway --config shop/shop.conf.example"
echo
echo "Optional font override:"
echo "  export RIDGEWAY_FONT=/Library/Fonts/Arial.ttf"
