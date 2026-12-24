import json, shutil, sim

shutil.copyfile("fort.json", "fort_backup.json")
with open("fort.json") as f:
    base_blocks = json.load(f)["blocks"]

sieges = [sim.generate_siege(50000 + i) for i in range(150)]
m_base, se_base, cost_base, st_base, _ = sim.evaluate_fort(base_blocks, sieges)
print(f"BASE: blk={len(base_blocks)} cost={cost_base} res={1000-cost_base} mean={m_base:.4f} +- {se_base:.4f} {st_base}")

# Print summary of current fort orbits
def ring_of(x, y): return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))
def euclid(x, y):
    dx, dy = max(11 - x, 0, x - 12), max(11 - y, 0, y - 12)
    return (dx*dx + dy*dy)**0.5

cmap = {(b["x"], b["y"], b["z"]): b["type"] for b in base_blocks}

def order_euclid(m):
    cols = {}
    for (x, y, z), tp in m.items():
        cols.setdefault((x, y), []).append((z, tp))
    out = []
    for xy in sorted(cols.keys(), key=lambda xy: (round(euclid(xy[0], xy[1]), 3), ring_of(xy[0], xy[1]), xy[0], xy[1])):
        for z, tp in sorted(cols[xy]):
            out.append({"x": xy[0], "y": xy[1], "z": z, "type": tp})
    return out

def orbit_xy(x, y):
    pts = set()
    for sx in (x, 23 - x):
        for sy in (y, 23 - y):
            pts.add((sx, sy)); pts.add((sy, sx))
    return tuple(sorted(pts))

# Test 6 surgical variants:
variants = []

# V1: Sheltered core interior (11,11, z=2,3) checkerboard wood (under stone shell & top -> fire pots NEVER hit first!)
m1 = dict(cmap)
for z in (2, 3, 4):
    for (x, y) in orbit_xy(11, 11):
        if (x, y, z+1) in m1 and ((x + y + z) % 2 == 0):
            m1[(x, y, z)] = "wood"
variants.append(("v1_core_chk_wood", m1))

# V2: Add isolated outer wood ram belt at de in (6.8, 8.6], checkerboarded ((x+y)%2==0) so 0 fire spread, extra ram HP + cheap!
m2 = dict(cmap)
for x in range(24):
    for y in range(24):
        if 6.8 < euclid(x, y) <= 8.6 and ((x + y) % 2 == 0) and (x, y, 0) not in m2:
            m2[(x, y, 0)] = "wood"
variants.append(("v2_outer_chk_wood_ram", m2))

# V3: Trim outermost stone ram orbit (save ~24-48 coins for repairs!) + replace with wood!
max_z0_de = max(euclid(x, y) for (x, y, z) in cmap if z == 0)
m3 = dict(cmap)
for (x, y, z) in list(m3.keys()):
    if z == 0 and abs(euclid(x, y) - max_z0_de) < 1e-6:
        m3[(x, y, 0)] = "wood"
variants.append(("v3_outer_ram_to_wood", m3))

# V4: Add z=1..2 on (8,9) orbit? Or add z=4 on (9,11) orbit (steeper boulder shield)?
m4 = dict(cmap)
for (x, y) in orbit_xy(9, 11):
    m4[(x, y, 4)] = "stone"
variants.append(("v4_r2_orth_z4", m4))

# V5: Upgrade 4 core-top base blocks (11,11,2) or 8 orthogonal (10,11,1) to iron while converting outer ram ring to wood
m5 = dict(m3)
for (x, y) in orbit_xy(10, 11):
    m5[(x, y, 1)] = "iron"
variants.append(("v5_iron_r1z1_wood_outer", m5))

# V6: V1 + V3 combined (more repair reserve!)
m6 = dict(m1)
for (x, y, z) in list(m6.keys()):
    if z == 0 and abs(euclid(x, y) - max_z0_de) < 1e-6:
        m6[(x, y, 0)] = "wood"
variants.append(("v6_core_chk_plus_outer_w", m6))

best_m = m_base
best_b = None
best_n = "BASE"

for name, mv in variants:
    try:
        bv = order_euclid(mv)
        mean, se, cost, st, _ = sim.evaluate_fort(bv, sieges)
        print(f"{name:25s}: blk={len(bv):3d} cost={cost:4d} res={1000-cost:3d} mean={mean:.4f} +- {se:.4f} (diff={mean-m_base:+.4f}) {st}")
        if mean > best_m + 0.08:
            best_m = mean
            best_b = bv
            best_n = name
    except Exception as e:
        print(f"{name:25s}: ERR {e}")

if best_b is not None:
    with open("fort.json", "w") as f:
        json.dump({"blocks": best_b}, f)
    print(f"SAVED {best_n} ({best_m:.4f}) to fort.json!")
