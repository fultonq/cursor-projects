# C17 desktop demos

This repo contains two SDL2/C17 applications:

| Binary | What it is |
|---|---|
| **`./ridgeway`** | **Ridgeway Auto** — text-based GUI for an auto repair / used-car / parts shop (text-file DB) |
| **`./blbg`** / **`./blbg-sdl`** | Bloomberg-style market monitor (ncurses + SDL2) |

## Ridgeway Auto Pro (primary)

Production shop counter system — see [`shop/README.md`](shop/README.md).  
**Target hosts:** macOS Apple Silicon (M4 Max) and Windows 11 Pro WSL2 Ubuntu — see [`docs/PLATFORMS.md`](docs/PLATFORMS.md).

### Download the project archive

Pre-built archives live in the repo (no agent Artifacts needed):

| File | Path |
|---|---|
| Zip | [`dist/ridgeway_auto_pro.zip`](dist/ridgeway_auto_pro.zip) |
| Tar.gz | [`dist/ridgeway_auto_pro.tar.gz`](dist/ridgeway_auto_pro.tar.gz) |

```bash
git clone https://origin.cursor.com/fulton-shannon/fin-pulse.git
cd fin-pulse
# archive is ready:
ls -la dist/ridgeway_auto_pro.zip
```

Or copy just the archive after clone:

```bash
cp dist/ridgeway_auto_pro.zip ~/Downloads/
```

```bash
./scripts/bootstrap-macos.sh    # Mac
./scripts/bootstrap-wsl.sh      # Win11 WSL Ubuntu
make doctor && make ridgeway && make test-shop
./ridgeway --config shop/shop.conf.example
```

Production seed: **1189 customers**, cars, ~2400 work orders, invoices/receipts, 480 parts, **27/9/9** staffing. Modules: WO lines, invoices, receipts, advanced search, **network print**, **internet check**, **email** (SMTP/outbox).

---

# BLBG Terminal

A Bloomberg-style market monitor written in **modern C17**. Two front ends share the same market tape:

- **`./blbg`** — ncurses TUI
- **`./blbg-sdl`** — SDL2 GUI experiment (hardware-accelerated window)

## Features

- **Watchlist (WEI)** — track symbols with live simulated ticks
- **Lookup (SECF)** — search by ticker, name, sector, or exchange
- **Description (DES)** — full quote panel (bid/ask, range, fundamentals)
- **Movers (TOP)** — largest absolute percent movers
- **Filters (F8)** — widget panel: text box, picklist, radios, checkboxes
- Wireframe boxes, scrollable lists with scrollbar, command text box
- Command line with function-code style verbs (`LOOKUP`, `ADD`, `REM`, `DES`, …)

## Requirements

- GCC or Clang with C17
- ncurses (wide): `libncurses-dev`
- SDL2 GUI: `libsdl2-dev`, `libsdl2-ttf-dev`, `fonts-dejavu-core`

## Build

```bash
make            # builds ridgeway + blbg + blbg-sdl + market.dat
make run-shop   # Ridgeway Auto SDL2 text GUI
make run        # BLBG ncurses TUI
make run-sdl    # BLBG SDL2 window
```

Regenerate market data only:

```bash
make data
```

## Usage

```bash
./blbg [path/to/market.dat]      # ncurses
./blbg-sdl [path/to/market.dat]  # SDL2
```

### Keyboard

| Key / command | Action |
|---|---|
| `F1`–`F5` / `F8` / `Tab` | Help, Watch, Lookup, DES, Movers, Filters (Tab cycles) |
| `F6` / `F7` / `F10` | Tick / toggle live / quit (`Ctrl-Q`) |
| `↑↓` `PgUp/Dn` `Home/End` | Navigate lists |
| `←→` `Ctrl-A/E/U/K` | Command-line caret, clear, kill |
| `Enter` | Run command or open DES |
| `Space` `/` `+` `-` `?` | DES / start LOOKUP / add / rem / help (empty CMD) |
| `Esc` | Clear command or leave DES/Help |

### Mouse

| Action | Result |
|---|---|
| Click tab / LIVE / F6–F10 | Switch view, toggle live, tick, quit |
| Click row | Select |
| Double-click row | Open DES |
| Right-click row or DES | Toggle watchlist |
| Scroll wheel | Move selection |
| Click `CMD>` | Place caret |

Bare ticker on the command line (e.g. `AAPL`) opens that security.

## Market data file

`data/market.dat` is a little-endian packed tape:

| Field | Description |
|---|---|
| Header | magic `BLBG`, version, vehicle count, record size, timestamp |
| Records | ~15 040 investment vehicles × 244 bytes |

Exact size: **3.500 MiB** (3 670 016 bytes). Includes recognizable anchors (`AAPL`, `SPY`, `BTC`, `EURUSD`, …) plus synthetic names for load testing search and scrolling.

## Project layout

```
include/     market.h, ui.h, widget.h, sdl_ui.h
src/         ncurses UI, SDL2 UI, market DB, widgets (C17)
tools/       market data generator
data/        generated market.dat
```

### Widget toolkit (`widget.h`)

Reusable ncurses controls used by the terminal:

| Widget | Role |
|---|---|
| Wireframe box | Bordered panels with titles / focus ring |
| Text box | Editable field with caret + horizontal scroll |
| Scroll | List viewport with scrollbar, keys + wheel |
| Radio | Exclusive sort options on Filters |
| Picklist | Drop-down asset-type filter |
| Checkbox | Live ticks, watch-only, gainers/losers |
