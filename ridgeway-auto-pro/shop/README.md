# Ridgeway Auto Pro

Production SDL2 **text-based counter system** (C17) for a neighborhood shop that repairs vehicles, sells used cars, and runs a parts counter. All records live in plain **pipe-delimited text files** — editable, greppable, and easy to back up.

**Version:** 1.2.0 — network print, internet check, email (SMTP/outbox); targets **macOS (M4 Max)** and **Win11 WSL Ubuntu**.

See [`docs/PLATFORMS.md`](../docs/PLATFORMS.md) for host setup.

## Staffing model (production seed)

| Role | Count | Stations |
|---|---|---|
| Auto technicians | 27 | Bays 1–27 |
| Parts sales | 9 | Parts A–I |
| Customer service | 9 | Desks 1–9 |

Seed data (`make seed-shop`): **1189 customers**, ~1500 vehicles, ~2400 work orders, **480** parts SKUs. Regeneratable via `python3 shop/tools/gen_seed.py`.

## Build & run

From the repository root:

```bash
# macOS (Apple Silicon) — or: ./scripts/bootstrap-macos.sh
brew install pkg-config sdl2 sdl2_ttf python3
export PKG_CONFIG_PATH="$(brew --prefix)/lib/pkgconfig:${PKG_CONFIG_PATH}"

# Win11 WSL Ubuntu — or: ./scripts/bootstrap-wsl.sh
sudo apt-get install -y build-essential pkg-config libsdl2-dev libsdl2-ttf-dev fonts-dejavu-core

make doctor            # arch + SDL sanity check
make ridgeway
./ridgeway --config shop/shop.conf.example
make test-shop         # headless (no display required)
make run-shop
```

Optional font override (especially on macOS): `export RIDGEWAY_FONT=/path/to/Mono.ttf`

### CLI

```
./ridgeway [options] [data_directory]

  -c, --config PATH   Load shop.conf (default: shop/shop.conf)
  -d, --data DIR      Override data directory
      --init-config   Write shop/shop.conf.example and exit
      --version       Print version
  -h, --help          Help
```

## Production features

| Feature | Behavior |
|---|---|
| **Atomic saves** | Each table writes to `*.tmp` then `rename()` into place |
| **Backup rotation** | On save, previous files rotate under `data/backup/*.N` (`backup_keep`) |
| **Named snapshots** | `BACKUP` command writes `data/backup/snap-YYYYMMDD-HHMMSS/` |
| **Audit log** | Append-only `data/audit.log` (START/STOP, CRUD, stock, sales) |
| **Validation** | Required fields, phone/email/VIN/year/price ranges on ADD/EDIT |
| **Referential guards** | Deletes blocked when open WOs or assignments remain |
| **Delete confirm** | `DEL <id> YES` (configurable) |
| **Single-instance lock** | `data/.ridgeway.lock` via `lockf` |
| **Autosave on exit** | Configurable; dirty DB warned if disabled |
| **Daily report** | `REPORT` → `data/reports/daily-*.txt` |
| **WO tickets** | `PRINT <wo_id>` → `data/tickets/WO-N.txt` |
| **Config file** | `shop/shop.conf` / `shop.conf.example` |

## Text database (`shop/data/`)

| File | Contents |
|---|---|
| `staff.txt` | Roster and roles |
| `customers.txt` | Customer accounts |
| `vehicles.txt` | Used-car lot + in-shop units |
| `parts.txt` | Parts inventory / bins / reorder points |
| `workorders.txt` | Repair tickets |
| `audit.log` | Operator audit trail (created at runtime) |
| `backup/` | Rotating + named snapshots |
| `reports/` | Exported daily reports |
| `tickets/` | Printed work-order tickets |

Changes mark the DB dirty (`*` in the header). `SAVE` (or exit with autosave) writes atomically.

## Screens (F-keys)

1. **Desk** — open tickets, lot, parts, crew, billing summary  
2. **Customers** — accounts + detail pane  
3. **Cars** — used inventory (on lot / sold / in shop / hold)  
4. **Parts** — SKU qty, bins, low-stock highlight  
5. **Work Orders** — tickets + line items (`WOLINE`, `WOSYNC`, `PRINT`)  
6. **Invoices** — bill from WO (`INVOICE`), status, `INVPRINT`  
7. **Receipts** — payments (`PAY`), `RCPPRINT`  
8. **Find** — advanced search (`Q entity=wo status=1 text=brake`)  
9. **Staff** — full roster  
10. **Help** — command reference  

### Billing, network, email & search commands

```
INVOICE 42              # create invoice from work order (7% tax)
INVSTATUS 10 1          # draft/sent/partial/paid/void
INVPRINT 10
PAY 10 150.00 card      # record receipt against invoice
RCPPRINT 5
NETSTATUS               # internet connectivity probe
NETHOST 192.168.1.50 9100
NETPRINT inv 10         # file / CUPS lp / JetDirect per shop.conf
EMAIL inv 10 cust@x.com # spool outbox; SMTP send if configured
EMAILTEST you@x.com
WOLINE 42 1|BRK-PAD|Pads|1|79.95|0
Q entity=invoice status=3 amin=100
QCLEAR
```


## CRUD & commands

| Action | How |
|---|---|
| **Create** | `Ins` / `Ctrl+N` or `ADD field\|field\|...` |
| **Read** | Browse, `SHOW <id>`, `FIND text` |
| **Update** | `Ctrl+E` or `EDIT <id> field\|field\|...` |
| **Delete** | `Del` then `DEL <id> YES` (or `DEACTIVATE <id>`) |

```
Customers: ADD Name|Phone|Email|Address|Notes
Cars:      ADD Year|Make|Model|Color|Miles|Price|VIN|Status
Parts:     ADD SKU|Name|Category|Qty|Reorder|Cost|Price|Bin
WO:        ADD CustID|VehID|TechID|CsID|Description
Staff:     ADD Name|Role(0/1/2)|Phone|Station

FIND honda
ASSIGN 3 5
STATUS 3 1
STOCK OIL-5W30-5Q -2
SELL 2 3
SAVE
BACKUP
REPORT
PRINT 1
VERSION
```

## Configuration

See `shop/shop.conf.example`. Key knobs: `shop_name`, `data_dir`, `labor_rate`, `default_cs_id`, `backup_keep`, `require_delete_confirm`, `audit_enabled`, `autosave_on_exit`, `single_instance_lock`.

## Safety notes

- Prefer `DEACTIVATE` over hard delete for customers/parts/staff you may need later.
- Open work orders block customer/vehicle/staff deletion until closed or reassigned.
- If the app says another instance holds the lock, close that session — only remove `.ridgeway.lock` if you are sure no process is running.
