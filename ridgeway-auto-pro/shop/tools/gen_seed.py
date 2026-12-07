#!/usr/bin/env python3
"""Generate Ridgeway Auto Pro production seed data (1189 customers + related)."""
from __future__ import annotations

import argparse
import os
import random
from pathlib import Path

CUSTOMER_COUNT = 1189
LOT_VEHICLES = 96
EXTRA_CAR_RATE = 0.18  # ~18% of customers own a second car
WO_MIN, WO_MAX = 1, 3  # work orders per customer
PART_COUNT = 480
TECH_COUNT = 27
PARTS_STAFF = 9
CS_STAFF = 9
LABOR_RATE = 129.00
SEED = 20261206

FIRST = [
    "James", "Maria", "Robert", "Lisa", "Andre", "Sofia", "Tom", "Aisha", "Helen",
    "Brian", "Nadia", "Mike", "Angela", "Jamal", "Chris", "Sara", "Diego", "Kelly",
    "Marcus", "Tina", "Ruth", "Sam", "Priya", "Chen", "Noah", "Emma", "Olivia",
    "Liam", "Ava", "William", "Isabella", "Mason", "Mia", "Ethan", "Charlotte",
    "Lucas", "Amelia", "Harper", "Evelyn", "Benjamin", "Abigail", "Henry", "Emily",
    "Alexander", "Elizabeth", "Michael", "Sofia", "Daniel", "Ella", "Matthew",
    "Scarlett", "David", "Grace", "Joseph", "Chloe", "Samuel", "Victoria", "John",
    "Riley", "Ryan", "Aria", "Nathan", "Lily", "Caleb", "Zoey", "Isaac", "Nora",
    "Owen", "Hannah", "Luke", "Addison", "Gabriel", "Eleanor", "Anthony", "Natalie",
    "Dylan", "Luna", "Leo", "Savannah", "Julian", "Brooklyn", "Aaron", "Leah",
    "Eli", "Zoe", "Thomas", "Stella", "Charles", "Hazel", "Christopher", "Violet",
    "Josiah", "Aurora", "Andrew", "Lucy", "Joshua", "Audrey", "Mateo", "Bella",
    "Dominic", "Claire", "Adrian", "Skylar", "Nolan", "Paisley", "Jordan", "Everly",
]

LAST = [
    "Whitaker", "Santos", "Chen", "Johansson", "Williams", "Rossi", "Bradley",
    "Rahman", "Park", "Foster", "Hassan", "Torres", "Brooks", "Wright", "Nguyen",
    "Patel", "Ramirez", "OBrien", "Kowalski", "Alvarez", "Okonkwo", "Shah",
    "Kim", "Garcia", "Martinez", "Lopez", "Gonzalez", "Hernandez", "Wilson",
    "Anderson", "Thomas", "Taylor", "Moore", "Jackson", "Martin", "Lee", "Perez",
    "Thompson", "White", "Harris", "Sanchez", "Clark", "Ramirez", "Lewis", "Robinson",
    "Walker", "Young", "Allen", "King", "Wright", "Scott", "Green", "Baker",
    "Adams", "Nelson", "Hill", "Campbell", "Mitchell", "Roberts", "Carter",
    "Phillips", "Evans", "Turner", "Torres", "Parker", "Collins", "Edwards",
    "Stewart", "Flores", "Morris", "Nguyen", "Murphy", "Rivera", "Cook", "Rogers",
    "Morgan", "Peterson", "Cooper", "Reed", "Bailey", "Bell", "Gomez", "Kelly",
    "Howard", "Ward", "Cox", "Diaz", "Richardson", "Wood", "Watson", "Brooks",
    "Bennett", "Gray", "James", "Reyes", "Cruz", "Hughes", "Price", "Myers",
    "Long", "Foster", "Sanders", "Ross", "Morales", "Powell", "Sullivan", "Russell",
    "Ortiz", "Jenkins", "Gutierrez", "Perry", "Butler", "Barnes", "Fisher", "Henderson",
]

STREETS = [
    "Elm St", "Oak Ave", "Harbor Rd", "Maple Ct", "Pine Blvd", "Cedar Ln",
    "Ridgeway", "Valley Dr", "Main St", "Lakeview", "Industrial Pkwy", "Bay Rd",
    "Highland Ave", "Sunset Blvd", "River Rd", "Park Place", "Church St",
    "Washington Ave", "Lincoln Way", "Depot St", "Mill Rd", "Orchard Ln",
]

NOTES = [
    "Fleet account", "Prefers morning drop-off", "Looking at used SUVs",
    "Warranty work", "Cash buyer", "Repeat customer", "Needs inspection sticker",
    "Parts special order", "Text before calling", "AAA member", "Corporate PO required",
    "VIP waiter", "Student discount", "Military discount", "Local delivery OK",
    "Wait in lounge", "Shuttle requested", "After-hours pickup", "", "", "",
]

MAKES_MODELS = [
    ("Honda", ["Accord", "Civic", "CR-V", "Pilot", "Odyssey", "HR-V"]),
    ("Toyota", ["Corolla", "Camry", "RAV4", "Highlander", "Tacoma", "Prius"]),
    ("Ford", ["F-150", "Escape", "Explorer", "Focus", "Mustang", "Edge"]),
    ("Chevrolet", ["Silverado", "Malibu", "Equinox", "Traverse", "Colorado", "Cruze"]),
    ("Nissan", ["Altima", "Sentra", "Rogue", "Pathfinder", "Frontier", "Maxima"]),
    ("Hyundai", ["Elantra", "Sonata", "Tucson", "Santa Fe", "Kona", "Palisade"]),
    ("Kia", ["Forte", "Optima", "Sportage", "Sorento", "Soul", "Telluride"]),
    ("VW", ["Jetta", "Golf", "Passat", "Tiguan", "Atlas", "Golf GTI"]),
    ("BMW", ["320i", "330i", "X3", "X5", "528i", "X1"]),
    ("Subaru", ["Outback", "Forester", "Impreza", "Crosstrek", "Legacy", "Ascent"]),
    ("Jeep", ["Wrangler", "Grand Cherokee", "Cherokee", "Compass", "Renegade"]),
    ("Mazda", ["Mazda3", "CX-5", "CX-9", "Mazda6", "CX-30"]),
    ("Acura", ["TLX", "MDX", "RDX", "ILX"]),
    ("Lexus", ["RX350", "ES350", "NX300", "IS300"]),
    ("GMC", ["Sierra", "Terrain", "Acadia", "Yukon"]),
]

COLORS = [
    "Silver", "White", "Blue", "Black", "Red", "Gray", "Pearl", "Green",
    "Burgundy", "Tan", "Orange", "Yellow", "Brown",
]

SERVICES = [
    "Oil change and multi-point inspection",
    "Brake pulsation diagnose and pads",
    "State inspection and oil change",
    "Battery test and replacement",
    "Tire rotation and balance",
    "Alignment check after curb strike",
    "AC recharge and leak test",
    "Check engine light diagnose",
    "Transmission fluid service",
    "Coolant flush and thermostat",
    "Timing belt inspection",
    "Serpentine belt and tensioner",
    "Alternator noise diagnose",
    "Starter intermittent no-crank",
    "Wheel bearing rumble LF",
    "Exhaust leak repair",
    "Wiper motor replacement",
    "Cabin and engine air filters",
    "Spark plugs and coils",
    "Pre-purchase inspection",
    "Pre-sale detail and safety check",
    "Waiting special-order water pump",
    "Customer request: tire rotation quote",
    "Fleet van: charging system check",
    "Suspension clunk over bumps",
    "Power window regulator RF",
    "Fuel pump pressure test",
    "O2 sensor bank 1 replacement",
    "Brake fluid flush DOT4",
    "Headlight aiming and bulb set",
    "Rust perforation estimate",
    "Door lock actuator RR",
    "Radiator hose seepage",
    "Differential fluid service",
    "EVAP purge solenoid code",
]

PART_CATALOG = [
    ("OIL", "Fluids", "Synthetic oil", ["5W-20", "5W-30", "0W-20", "5W-40", "10W-30"], "qt"),
    ("FLT", "Filters", "Filter", ["oil", "air", "cabin", "fuel"], "ea"),
    ("BRK", "Brakes", "Brake", ["pad set", "rotor", "caliper", "hose", "hardware"], "ea"),
    ("BAT", "Electrical", "Battery", ["H5", "H6", "H7", "Group 65", "AGM"], "ea"),
    ("WIP", "Wipers", "Wiper", ["18in", "20in", "22in", "24in", "26in"], "ea"),
    ("SPK", "Ignition", "Spark plug", ["iridium", "platinum", "copper", "coil-on-plug"], "set"),
    ("ALT", "Electrical", "Alternator reman", ["compact", "truck", "hybrid"], "ea"),
    ("STR", "Electrical", "Starter reman", ["compact", "truck", "diesel"], "ea"),
    ("TIRE", "Tires", "Tire", ["205/55R16", "215/60R16", "225/65R17", "245/75R16", "265/70R17"], "ea"),
    ("COOL", "Fluids", "Coolant", ["50/50 gal", "concentrate", "HOAT"], "gal"),
    ("TRANS", "Fluids", "ATF", ["Dexron VI", "Mercon LV", "CVT", "DSG"], "qt"),
    ("HUB", "Drivetrain", "Hub assembly", ["front ABS", "rear ABS", "non-ABS"], "ea"),
    ("BELT", "Belts", "Belt", ["serpentine", "timing", "V-belt"], "ea"),
    ("O2", "Emissions", "O2 sensor", ["upstream", "downstream", "wideband"], "ea"),
    ("BULB", "Electrical", "Bulb", ["H11", "9005", "9006", "3157", "LED kit"], "ea"),
    ("SUSP", "Suspension", "Suspension", ["strut", "shock", "control arm", "link"], "ea"),
    ("EXH", "Exhaust", "Exhaust", ["muffler", "resonator", "flex pipe", "cat"], "ea"),
    ("HVAC", "HVAC", "A/C", ["compressor", "condenser", "orifice", "R134a"], "ea"),
    ("FUEL", "Fuel", "Fuel", ["pump", "filter", "injector", "pressure reg"], "ea"),
    ("SHOP", "Supplies", "Shop supply", ["rags", "gloves", "brake clean", "penetrant"], "ea"),
]

TECH_FIRST = [
    "Mike", "Angela", "Jamal", "Chris", "Sara", "Diego", "Kelly", "Marcus", "Tina",
    "Luis", "Heather", "Omar", "Paige", "Derek", "Nina", "Carl", "Irene", "Victor",
    "Jade", "Troy", "Maya", "Sean", "Gina", "Brett", "Lana", "Hugo", "Quinn",
]
PARTS_FIRST = [
    "Ruth", "Sam", "Priya", "Elena", "Wade", "Nora", "Keith", "Ivy", "Dale",
]
CS_FIRST = [
    "Helen", "Brian", "Nadia", "Claire", "Owen", "Tessa", "Grant", "Mira", "Paul",
]
STAFF_LAST = [
    "Torres", "Brooks", "Wright", "Nguyen", "Patel", "Ramirez", "OBrien", "Chen",
    "Kowalski", "Alvarez", "Okonkwo", "Shah", "Park", "Foster", "Hassan", "Kim",
    "Vargas", "Singh", "Murphy", "Cohen", "Diaz", "Baker", "Frost", "Nguyen",
    "Lopez", "Grant", "Hayes", "Cole", "Reed", "Stone", "West", "Fox", "Lane",
]


def vin_for(rng: random.Random, n: int) -> str:
    # Pseudo-VIN: 17 chars, unique-ish
    alphabet = "ABCDEFGHJKLMNPRSTUVWXYZ0123456789"
    body = "".join(rng.choice(alphabet) for _ in range(11))
    return f"1{body}{n:05d}"[:17]


def write_staff(path: Path, rng: random.Random) -> list[dict]:
    rows = []
    sid = 1
    used_names: set[str] = set()
    for i in range(TECH_COUNT):
        for attempt in range(50):
            name = f"{TECH_FIRST[(i + attempt) % len(TECH_FIRST)]} {STAFF_LAST[(i * 3 + attempt) % len(STAFF_LAST)]}"
            if name not in used_names:
                used_names.add(name)
                break
        else:
            name = f"Tech {i + 1}"
        rows.append({
            "id": sid, "name": name, "role": 0,
            "phone": f"555-{2100 + i}", "bay": f"Bay {i + 1}", "active": 1,
        })
        sid += 1
    for i in range(PARTS_STAFF):
        for attempt in range(50):
            name = f"{PARTS_FIRST[(i + attempt) % len(PARTS_FIRST)]} {STAFF_LAST[(i * 5 + 1 + attempt) % len(STAFF_LAST)]}"
            if name not in used_names:
                used_names.add(name)
                break
        else:
            name = f"Parts {i + 1}"
        rows.append({
            "id": sid, "name": name, "role": 1,
            "phone": f"555-{2200 + i}", "bay": f"Parts {chr(ord('A') + i)}", "active": 1,
        })
        sid += 1
    for i in range(CS_STAFF):
        for attempt in range(50):
            name = f"{CS_FIRST[(i + attempt) % len(CS_FIRST)]} {STAFF_LAST[(i * 11 + 2 + attempt) % len(STAFF_LAST)]}"
            if name not in used_names:
                used_names.add(name)
                break
        else:
            name = f"CS {i + 1}"
        rows.append({
            "id": sid, "name": name, "role": 2,
            "phone": f"555-{2300 + i}", "bay": f"Desk {i + 1}", "active": 1,
        })
        sid += 1

    with path.open("w", encoding="utf-8") as fp:
        fp.write("# id|name|role|phone|bay_or_desk|active\n")
        fp.write("# role: 0=Technician 1=Parts Sales 2=Customer Svc\n")
        for r in rows:
            fp.write(
                f"{r['id']}|{r['name']}|{r['role']}|{r['phone']}|{r['bay']}|{r['active']}\n"
            )
    return rows


def write_customers(path: Path, rng: random.Random) -> list[dict]:
    rows = []
    used = set()
    for i in range(1, CUSTOMER_COUNT + 1):
        while True:
            fn = rng.choice(FIRST)
            ln = rng.choice(LAST)
            name = f"{fn} {ln}"
            key = (name, i)
            if key not in used:
                used.add(key)
                break
        if i > 1 and rng.random() < 0.04:
            name = f"{fn} {ln} {i}"  # rare uniqueness disambiguation
        street_no = rng.randint(1, 999)
        addr = f"{street_no} {rng.choice(STREETS)}"
        email = f"{fn.lower()}.{ln.lower()}{i}@mail.test"
        rows.append({
            "id": i,
            "name": name[:63],
            "phone": f"555-{(1000 + i) % 9000:04d}",
            "email": email[:63],
            "address": addr[:95],
            "notes": rng.choice(NOTES)[:127],
            "active": 0 if rng.random() < 0.02 else 1,
        })
    with path.open("w", encoding="utf-8") as fp:
        fp.write("# id|name|phone|email|address|notes|active\n")
        for r in rows:
            fp.write(
                f"{r['id']}|{r['name']}|{r['phone']}|{r['email']}|{r['address']}|{r['notes']}|{r['active']}\n"
            )
    return rows


def pick_vehicle(rng: random.Random) -> tuple[str, str, int, str]:
    make, models = rng.choice(MAKES_MODELS)
    model = rng.choice(models)
    year = rng.randint(2008, 2026)
    color = rng.choice(COLORS)
    return make, model, year, color


def write_vehicles(
    path: Path, rng: random.Random, customers: list[dict]
) -> list[dict]:
    rows = []
    vid = 1

    # Dealer lot / inventory
    for _ in range(LOT_VEHICLES):
        make, model, year, color = pick_vehicle(rng)
        miles = rng.randint(8000, 160000)
        price = round(rng.uniform(4500, 42000), 2)
        status = rng.choices([0, 0, 0, 3], weights=[70, 15, 10, 5])[0]  # mostly on lot
        rows.append({
            "id": vid,
            "vin": vin_for(rng, vid),
            "year": year,
            "make": make,
            "model": model,
            "color": color,
            "mileage": miles,
            "price": price,
            "status": status,
            "customer_id": 0,
            "notes": rng.choice(["Clean Carfax", "Dealer trade-in", "Fresh brakes tires", "One-owner", ""]),
        })
        vid += 1

    # One car per customer (+ occasional second)
    for c in customers:
        cars = 1 + (1 if rng.random() < EXTRA_CAR_RATE else 0)
        for _ in range(cars):
            make, model, year, color = pick_vehicle(rng)
            miles = rng.randint(12000, 210000)
            # Customer-owned: in shop / hold / sold-from-lot style
            status = rng.choices([2, 3, 1, 0], weights=[45, 20, 25, 10])[0]
            price = round(rng.uniform(0, 35000), 2) if status == 1 else 0.0
            rows.append({
                "id": vid,
                "vin": vin_for(rng, vid),
                "year": year,
                "make": make,
                "model": model,
                "color": color,
                "mileage": miles,
                "price": price,
                "status": status,
                "customer_id": c["id"],
                "notes": rng.choice(["Customer vehicle", "Shop ticket vehicle", "Trade appraisal", ""]),
            })
            vid += 1

    with path.open("w", encoding="utf-8") as fp:
        fp.write("# id|vin|year|make|model|color|mileage|price|status|customer_id|notes\n")
        for r in rows:
            fp.write(
                f"{r['id']}|{r['vin']}|{r['year']}|{r['make']}|{r['model']}|{r['color']}|"
                f"{r['mileage']}|{r['price']:.2f}|{r['status']}|{r['customer_id']}|{r['notes']}\n"
            )
    return rows


def write_parts(path: Path, rng: random.Random) -> list[dict]:
    rows = []
    pid = 1
    while pid <= PART_COUNT:
        for prefix, cat, base, variants, _unit in PART_CATALOG:
            if pid > PART_COUNT:
                break
            for var in variants:
                if pid > PART_COUNT:
                    break
                sku = f"{prefix}-{var.upper().replace(' ', '-').replace('/', '-')[:12]}-{pid:03d}"
                name = f"{base} {var}"[:63]
                qty = rng.randint(0, 80)
                reorder = max(2, qty // 4 if qty else rng.randint(2, 8))
                cost = round(rng.uniform(1.5, 220.0), 2)
                price = round(cost * rng.uniform(1.4, 2.3), 2)
                if cat == "Supplies" and rng.random() < 0.3:
                    price = 0.0
                aisle = rng.choice("ABCDEFY")
                loc = f"{aisle}-{rng.randint(1, 20):02d}"
                if cat == "Tires":
                    loc = "YARD"
                if cat == "Supplies":
                    loc = "SHOP"
                rows.append({
                    "id": pid,
                    "sku": sku[:19],
                    "name": name,
                    "category": cat[:23],
                    "qty": qty,
                    "reorder_at": reorder,
                    "cost": cost,
                    "price": price,
                    "location": loc[:15],
                    "active": 0 if rng.random() < 0.03 else 1,
                })
                pid += 1

    with path.open("w", encoding="utf-8") as fp:
        fp.write("# id|sku|name|category|qty|reorder_at|cost|price|location|active\n")
        for r in rows:
            fp.write(
                f"{r['id']}|{r['sku']}|{r['name']}|{r['category']}|{r['qty']}|{r['reorder_at']}|"
                f"{r['cost']:.2f}|{r['price']:.2f}|{r['location']}|{r['active']}\n"
            )
    return rows


def date_for(rng: random.Random, open_bias_recent: bool = True) -> tuple[str, str]:
    # Opened between 2025-01 and 2026-12
    y = 2026 if open_bias_recent and rng.random() < 0.7 else rng.choice([2025, 2026])
    m = rng.randint(1, 12)
    d = rng.randint(1, 28)
    opened = f"{y}-{m:02d}-{d:02d}"
    closed = ""
    return opened, closed


def write_workorders(
    path: Path,
    rng: random.Random,
    customers: list[dict],
    vehicles: list[dict],
    staff: list[dict],
) -> list[dict]:
    techs = [s for s in staff if s["role"] == 0]
    css = [s for s in staff if s["role"] == 2]
    by_cust: dict[int, list[dict]] = {}
    for v in vehicles:
        if v["customer_id"]:
            by_cust.setdefault(v["customer_id"], []).append(v)

    rows = []
    wid = 1
    for c in customers:
        n_wo = rng.randint(WO_MIN, WO_MAX)
        # ensure inactive customers lean closed
        for _ in range(n_wo):
            veh_list = by_cust.get(c["id"], [])
            veh = rng.choice(veh_list) if veh_list and rng.random() < 0.85 else None
            tech = rng.choice(techs)
            cs = rng.choice(css)
            status = rng.choices(
                [0, 1, 2, 3, 4],
                weights=[18, 28, 12, 14, 28],
            )[0]
            if c["active"] == 0:
                status = 4
            opened, _ = date_for(rng)
            closed = ""
            if status == 4:
                # close a few days later
                y, m, d = map(int, opened.split("-"))
                d = min(28, d + rng.randint(0, 5))
                closed = f"{y}-{m:02d}-{d:02d}"
            desc = rng.choice(SERVICES)
            labor_h = round(rng.choice([0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.5]), 2)
            if status == 0:
                labor_h = 0.0
            parts_total = round(rng.choice([0.0, 14.95, 24.95, 39.95, 54.0, 79.95, 129.0, 189.0, 279.0]), 2)
            if status in (0, 2) and rng.random() < 0.4:
                parts_total = 0.0
            tech_id = tech["id"] if status != 0 or rng.random() < 0.3 else 0
            if status == 0 and rng.random() < 0.5:
                tech_id = 0
            rows.append({
                "id": wid,
                "customer_id": c["id"],
                "vehicle_id": veh["id"] if veh else 0,
                "tech_id": tech_id,
                "cs_id": cs["id"],
                "status": status,
                "opened": opened,
                "closed": closed,
                "description": desc[:159],
                "labor_hours": labor_h,
                "labor_rate": LABOR_RATE,
                "parts_total": parts_total,
            })
            wid += 1

    with path.open("w", encoding="utf-8") as fp:
        fp.write(
            "# id|customer_id|vehicle_id|tech_id|cs_id|status|opened|closed|"
            "description|labor_hours|labor_rate|parts_total\n"
        )
        for r in rows:
            fp.write(
                f"{r['id']}|{r['customer_id']}|{r['vehicle_id']}|{r['tech_id']}|{r['cs_id']}|"
                f"{r['status']}|{r['opened']}|{r['closed']}|{r['description']}|"
                f"{r['labor_hours']:.2f}|{r['labor_rate']:.2f}|{r['parts_total']:.2f}\n"
            )
    return rows


def write_billing(
    out: Path,
    rng: random.Random,
    workorders: list[dict],
    staff: list[dict],
) -> tuple[int, int, int, int]:
    """Generate wo_lines, invoices, invoice_lines, receipts for a subset of WOs."""
    css = [s for s in staff if s["role"] == 2]
    wo_lines: list[dict] = []
    invoices: list[dict] = []
    inv_lines: list[dict] = []
    receipts: list[dict] = []
    lid = 1
    iid = 1
    ilid = 1
    rid = 1
    tax_rate = 0.07

    # Lines for every WO that has labor or parts
    for wo in workorders:
        if wo["labor_hours"] > 0:
            wo_lines.append({
                "id": lid, "wo": wo["id"], "kind": 0, "part_id": 0, "sku": "LABOR",
                "desc": f"Labor - {wo['description'][:80]}",
                "qty": 1.0, "price": wo["labor_rate"], "hours": wo["labor_hours"],
            })
            lid += 1
        if wo["parts_total"] > 0:
            wo_lines.append({
                "id": lid, "wo": wo["id"], "kind": 1, "part_id": 0, "sku": "PARTS",
                "desc": "Parts package",
                "qty": 1.0, "price": wo["parts_total"], "hours": 0.0,
            })
            lid += 1

    # Invoices for closed + ready WOs (~ and some in-progress)
    for wo in workorders:
        if wo["status"] not in (3, 4) and not (wo["status"] == 1 and rng.random() < 0.15):
            continue
        if rng.random() < 0.08:
            continue
        sub = wo["labor_hours"] * wo["labor_rate"] + wo["parts_total"]
        if sub <= 0:
            sub = round(rng.uniform(45, 220), 2)
        tax = round(sub * tax_rate, 2)
        total = round(sub + tax, 2)
        if wo["status"] == 4:
            status = rng.choices([1, 2, 3], weights=[15, 15, 70])[0]
        elif wo["status"] == 3:
            status = rng.choices([0, 1, 2], weights=[40, 40, 20])[0]
        else:
            status = 0
        paid = 0.0
        if status == 3:
            paid = total
        elif status == 2:
            paid = round(total * rng.uniform(0.2, 0.8), 2)
        issued = wo["closed"] if wo["closed"] else wo["opened"]
        y, m, d = map(int, issued.split("-"))
        due_d = min(28, d + 14)
        due = f"{y}-{m:02d}-{due_d:02d}"
        inv = {
            "id": iid,
            "number": f"INV-{iid:05d}",
            "customer_id": wo["customer_id"],
            "wo": wo["id"],
            "status": status,
            "issued": issued,
            "due": due,
            "subtotal": sub,
            "tax_rate": tax_rate,
            "tax": tax,
            "total": total,
            "paid": paid,
            "notes": f"From WO #{wo['id']}",
        }
        invoices.append(inv)
        # lines
        if wo["labor_hours"] > 0:
            inv_lines.append({
                "id": ilid, "invoice_id": iid, "sku": "LABOR",
                "desc": wo["description"][:80],
                "qty": wo["labor_hours"], "price": wo["labor_rate"],
                "total": round(wo["labor_hours"] * wo["labor_rate"], 2),
            })
            ilid += 1
        if wo["parts_total"] > 0:
            inv_lines.append({
                "id": ilid, "invoice_id": iid, "sku": "PARTS",
                "desc": "Parts", "qty": 1.0, "price": wo["parts_total"],
                "total": wo["parts_total"],
            })
            ilid += 1
        if wo["labor_hours"] <= 0 and wo["parts_total"] <= 0:
            inv_lines.append({
                "id": ilid, "invoice_id": iid, "sku": "SVC",
                "desc": wo["description"][:80], "qty": 1.0, "price": sub,
                "total": sub,
            })
            ilid += 1

        if paid > 0:
            method = rng.choice([0, 1, 1, 1, 2])
            cashier = rng.choice(css)["id"] if css else 0
            receipts.append({
                "id": rid,
                "number": f"RCP-{rid:05d}",
                "invoice_id": iid,
                "customer_id": wo["customer_id"],
                "method": method,
                "amount": paid if status == 3 else paid,
                "paid_at": issued,
                "cashier_id": cashier,
                "notes": "seed payment",
            })
            rid += 1
        iid += 1

    with (out / "wo_lines.txt").open("w", encoding="utf-8") as fp:
        fp.write("# id|workorder_id|kind|part_id|sku|description|qty|unit_price|hours\n")
        fp.write("# kind: 0=Labor 1=Part 2=Fee\n")
        for r in wo_lines:
            fp.write(
                f"{r['id']}|{r['wo']}|{r['kind']}|{r['part_id']}|{r['sku']}|{r['desc']}|"
                f"{r['qty']:.2f}|{r['price']:.2f}|{r['hours']:.2f}\n"
            )
    with (out / "invoices.txt").open("w", encoding="utf-8") as fp:
        fp.write(
            "# id|number|customer_id|workorder_id|status|issued|due|subtotal|tax_rate|tax|total|paid|notes\n"
        )
        fp.write("# status: 0=Draft 1=Sent 2=Partial 3=Paid 4=Void\n")
        for r in invoices:
            fp.write(
                f"{r['id']}|{r['number']}|{r['customer_id']}|{r['wo']}|{r['status']}|"
                f"{r['issued']}|{r['due']}|{r['subtotal']:.2f}|{r['tax_rate']:.4f}|"
                f"{r['tax']:.2f}|{r['total']:.2f}|{r['paid']:.2f}|{r['notes']}\n"
            )
    with (out / "invoice_lines.txt").open("w", encoding="utf-8") as fp:
        fp.write("# id|invoice_id|sku|description|qty|unit_price|line_total\n")
        for r in inv_lines:
            fp.write(
                f"{r['id']}|{r['invoice_id']}|{r['sku']}|{r['desc']}|"
                f"{r['qty']:.2f}|{r['price']:.2f}|{r['total']:.2f}\n"
            )
    with (out / "receipts.txt").open("w", encoding="utf-8") as fp:
        fp.write(
            "# id|number|invoice_id|customer_id|method|amount|paid_at|cashier_id|notes\n"
        )
        fp.write("# method: 0=Cash 1=Card 2=Check 3=Other\n")
        for r in receipts:
            fp.write(
                f"{r['id']}|{r['number']}|{r['invoice_id']}|{r['customer_id']}|{r['method']}|"
                f"{r['amount']:.2f}|{r['paid_at']}|{r['cashier_id']}|{r['notes']}\n"
            )
    return len(wo_lines), len(invoices), len(inv_lines), len(receipts)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--out", default="shop/data", help="output data directory")
    ap.add_argument("--seed", type=int, default=SEED)
    args = ap.parse_args()
    rng = random.Random(args.seed)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    staff = write_staff(out / "staff.txt", rng)
    customers = write_customers(out / "customers.txt", rng)
    vehicles = write_vehicles(out / "vehicles.txt", rng, customers)
    parts = write_parts(out / "parts.txt", rng)
    workorders = write_workorders(out / "workorders.txt", rng, customers, vehicles, staff)
    n_lines, n_inv, n_il, n_rcp = write_billing(out, rng, workorders, staff)

    print(
        f"Wrote {out}: "
        f"staff={len(staff)} (tech={TECH_COUNT}/parts={PARTS_STAFF}/cs={CS_STAFF}) "
        f"customers={len(customers)} vehicles={len(vehicles)} "
        f"parts={len(parts)} workorders={len(workorders)} "
        f"wo_lines={n_lines} invoices={n_inv} inv_lines={n_il} receipts={n_rcp}"
    )


if __name__ == "__main__":
    main()
