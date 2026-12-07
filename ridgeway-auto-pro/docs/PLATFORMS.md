# Target platforms

Ridgeway Auto Pro is developed as portable **C17 + SDL2** for continued work on:

| Host | Notes |
|---|---|
| **macOS on Apple Silicon (M4 Max)** | Native `arm64`, Homebrew SDL2 |
| **Windows 11 Pro + WSL2 Ubuntu** | Linux userland; GUI via **WSLg** (preferred) |

The same git tree builds both. Text-file databases (`shop/data/*.txt`) are portable across these hosts.

## Quick start

### macOS (M4 Max / Apple Silicon)

```bash
chmod +x scripts/bootstrap-macos.sh
./scripts/bootstrap-macos.sh

# or manually:
brew install pkg-config sdl2 sdl2_ttf python3
export PATH="$(brew --prefix)/bin:$PATH"
export PKG_CONFIG_PATH="$(brew --prefix)/lib/pkgconfig:${PKG_CONFIG_PATH}"
make ridgeway test-shop
./ridgeway --config shop/shop.conf.example
```

Tips:

- Use **Terminal** or **iTerm** from the Mac side (not a remote X session).
- If fonts fail: `export RIDGEWAY_FONT="/System/Library/Fonts/Supplemental/Courier New.ttf"`
- Prefer Homebrew under `/opt/homebrew` on Apple Silicon (not Rosetta `/usr/local` unless intentional).
- `make doctor` prints compiler, arch, and SDL pkg-config status.

### Windows 11 Pro — WSL2 Ubuntu

```powershell
# From PowerShell (once): ensure WSL2 + Ubuntu
wsl --update
wsl --set-default-version 2
wsl -l -v
```

Inside Ubuntu:

```bash
chmod +x scripts/bootstrap-wsl.sh
./scripts/bootstrap-wsl.sh

make ridgeway test-shop
./ridgeway --config shop/shop.conf.example
```

Tips:

- **WSLg** (Win11) provides GUI windows automatically — keep Windows updated.
- If only headless: `make test-shop` still validates DB/modules without a display.
- Clone the repo **inside the WSL filesystem** (`~/…`), not under `/mnt/c/…`, for faster I/O and correct file locking.
- Line endings: repo uses LF (see `.gitattributes`).

## Shared workflow

```bash
make doctor          # dependency / arch sanity check
make ridgeway        # GUI binary
make test-shop       # headless smoke tests
make seed-shop       # regenerate large seed DB
make run-shop        # launch with example config
```

Config and data stay in-tree:

- `shop/shop.conf` / `shop/shop.conf.example`
- `shop/data/*.txt` (customers, WOs, invoices, receipts, …)

## Portability notes

| Concern | Approach |
|---|---|
| Compiler | `gcc` (Linux/WSL) or `clang` (macOS); both `-std=c17` |
| SDL2 | `pkg-config sdl2 SDL2_ttf` (Homebrew or apt) |
| Lockfile | POSIX `fcntl` advisory lock (macOS + Linux/WSL) |
| Time | `localtime_r` via `shop_localtime()` |
| Fonts | Multi-path search + `RIDGEWAY_FONT` override |
| Paths | Relative `shop/data` — run from repo root |

## Network, printing, and email

Configured in `shop/shop.conf` (see `shop/shop.conf.example`):

| Feature | Commands | Notes |
|---|---|---|
| Internet check | `NETSTATUS`, `NETHOST host port` | TCP probe (default `1.1.1.1:443`) |
| Network print | `NETPRINT wo\|inv\|rcpt <id>` | `print_via=file\|lp\|jetdirect` |
| Email | `EMAIL inv 12 to@x.com`, `EMAILTEST` | curl SMTP; always spools `data/outbox/` |

```bash
# macOS / WSL — SMTP password via env (preferred)
export RIDGEWAY_SMTP_PASS='...'
# shop.conf:
#   smtp_enabled = true
#   smtp_host = smtp.example.com
#   smtp_user = shop@example.com
#   print_via = jetdirect
#   printer_host = 192.168.1.50
```

Install `curl` for outbound SMTP TLS (Homebrew/apt usually present). JetDirect uses raw TCP **9100**.

## Further development

Keep platform-specific code behind `shop/include/platform.h` / `shop/src/platform.c`. Prefer POSIX APIs that exist on both Darwin and Linux. Avoid Linux-only glibc extensions in new modules; if needed, guard with `#ifdef __linux__`.
