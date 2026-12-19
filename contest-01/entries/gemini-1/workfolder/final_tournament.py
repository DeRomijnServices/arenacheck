import json, math, time
import sim_py

t0 = time.time()
bank4000 = sim_py.lib.create_bank(4000, 88888888)
bank800  = sim_py.lib.create_bank(800, 42424242)

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def dist_xy(x, y):
    return math.hypot(x + 0.5 - 12.0, y + 0.5 - 12.0)

def dxyz(x, y, z):
    return max(11 - x, 0, x - 12), max(11 - y, 0, y - 12), max(0 - z, 0, z - 1)

def make_candidate(rz, z0_outer=None, inner_iron_z0=False, inner_iron_all=False, roof_checker=False, order_style="r_plus_z"):
    filled = set()
    for z, rmax in enumerate(rz):
        for x in range(24):
            for y in range(24):
                if is_core(x, y, z): continue
                if dist_xy(x, y) <= rmax + 1e-9:
                    if z == 0 or is_core(x, y, z - 1) or (x, y, z - 1) in filled:
                        filled.add((x, y, z))

    cells = {}
    for (x, y, z) in filled:
        dx, dy, dz = dxyz(x, y, z)
        l1 = dx + dy + dz
        if inner_iron_all and l1 == 1:
            bt = "iron"
        elif inner_iron_z0 and l1 == 1 and z == 0:
            bt = "iron"
        elif roof_checker and z >= 1 and l1 == 1:
            bt = "wood" if (x + y + z) % 2 == 1 else "stone"
        else:
            bt = "stone"
        cells[(x, y, z)] = bt

    if z0_outer is not None:
        r_in, r_out, mode = z0_outer
        for x in range(24):
            for y in range(24):
                if is_core(x, y, 0) or (x, y, 0) in cells: continue
                r = dist_xy(x, y)
                dx, dy, _ = dxyz(x, y, 0)
                if mode == "l1_stone":
                    if dx + dy <= r_out:
                        cells[(x, y, 0)] = "stone"
                elif mode == "l1_wood_fb":
                    if dx + dy <= r_out:
                        cells[(x, y, 0)] = "stone" if (dx == 0 or dy == 0) else "wood"
                elif r_in <= r <= r_out:
                    if mode == "wood_fb":
                        cells[(x, y, 0)] = "stone" if (x in (11, 12) or y in (11, 12)) else "wood"
                    elif mode == "checker":
                        cells[(x, y, 0)] = "wood" if (x + y) % 2 == 0 else "stone"
                    elif mode == "stone":
                        cells[(x, y, 0)] = "stone"

    items = list(cells.items())
    if order_style == "r_plus_z":
        items.sort(key=lambda kv: (dist_xy(kv[0][0], kv[0][1]) + 0.35 * max(0, kv[0][2] - 1), kv[0][2]))
    elif order_style == "l1_strict":
        def k1(kv):
            (x, y, z), _ = kv
            dx, dy, dz = dxyz(x, y, z)
            return (dx + dy + 0.6 * dz + 0.01 * dist_xy(x, y), z)
        items.sort(key=k1)
    elif order_style == "dome_before_ram":
        def k2(kv):
            (x, y, z), _ = kv
            r = dist_xy(x, y)
            # Repair inner core (r<=2.4) first, then dome (z>=1 or r<=3.3), then outer ram ring!
            tier = 0 if (r <= 2.4 and z <= 2) else (1 if r <= 3.4 else 2)
            return (tier, r + 0.3 * max(0, z - 1), z)
        items.sort(key=k2)

    return [{"x": x, "y": y, "z": z, "type": bt} for (x, y, z), bt in items]

cands = []
# Fine sweep around top geometric profiles & repair orders
rz_list = [
    [5.6, 3.2, 2.9, 2.6, 1.9],
    [5.9, 3.2, 2.9, 2.6, 1.9],
    [6.2, 3.2, 2.9, 2.6, 1.9],
    [6.5, 3.2, 2.9, 2.6, 1.9],
    [6.2, 3.2, 2.9, 2.3, 1.6],
    [6.2, 3.0, 2.9, 2.6, 1.9],
    [6.2, 3.4, 3.0, 2.6, 1.9],
    [6.2, 3.2, 2.9, 2.6, 2.2, 1.5],
    [5.2, 3.2, 2.9, 2.6, 1.9],
    [4.6, 3.2, 2.9, 2.6, 1.9],
]
z0_opts = [
    None,
    (4.6, 7.6, "wood_fb"),
    (5.2, 8.2, "wood_fb"),
    (5.2, 7.6, "checker"),
    (0.0, 6.0, "l1_stone"),
    (0.0, 7.0, "l1_stone"),
    (0.0, 8.0, "l1_wood_fb"),
]

for rz in rz_list:
    for z0o in z0_opts:
        for i_z0 in (False, True):
            for ord_s in ("r_plus_z", "l1_strict", "dome_before_ram"):
                b = make_candidate(rz, z0o, inner_iron_z0=i_z0, order_style=ord_s)
                c = sim_py.fort_cost(b)
                if 450 <= c <= 850:
                    cands.append((f"rz={rz} z0={z0o} iz0={i_z0} ord={ord_s}", b))

# Deduplicate by exact block tuple
uniq = {}
for name, b in cands:
    key = tuple((x["x"], x["y"], x["z"], x["type"]) for x in b)
    if key not in uniq:
        uniq[key] = (name, b)

# Also load best_opt.json, best_climb.json, best_l1.json
for fn in ("best_opt.json", "best_climb.json", "best_l1.json"):
    try:
        b = json.load(open(fn))["blocks"]
        key = tuple((x["x"], x["y"], x["z"], x["type"]) for x in b)
        uniq[key] = (fn, b)
    except Exception:
        pass

print(f"Screening {len(uniq)} unique candidates on 800 sieges...")
screen = []
for name, b in uniq.values():
    if sim_py.validate(b) != 0: continue
    d = sim_py.evaluate_diag(bank800, b, False, 800)
    screen.append((d.mean_waves, name, b))

screen.sort(reverse=True, key=lambda x: x[0])
print("\nTop 10 evaluated on 4,000 sieges:")
top4000 = []
for sc800, name, b in screen[:12]:
    d = sim_py.evaluate_diag(bank4000, b, False, 4000)
    top4000.append((d.mean_waves, d, name, b))

top4000.sort(reverse=True, key=lambda x: x[0])
for i, (mw, d, name, b) in enumerate(top4000[:10]):
    c = sim_py.fort_cost(b)
    print(f"#{i+1}: {d.mean_waves:6.3f} +- {d.se_waves:4.3f} | Cost={c:3d} Blk={len(b):3d} | CoinsL={d.mean_coins_left:4.1f} RamD={d.ram_deaths:4d} BldD={d.boulder_deaths:4d} No$={d.out_of_coins:4d} | {name}")
    if i < 4:
        sim_py.save_fort(b, f"cand_{i+1}.json")
