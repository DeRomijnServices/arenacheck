import json
import sim

sieges = [sim.generate_siege(3000 + i) for i in range(200)]

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def l1_dist_core(x, y):
    return max(11 - x, 0, x - 12) + max(11 - y, 0, y - 12)

def euclid_dist_core(x, y):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return (dx * dx + dy * dy) ** 0.5

def build_lean_fort(
    r0_top_z=6,          # core tower z=2..r0_top_z
    r1_top_z=5,          # r=1 ring z=1..r1_top_z (or z=2..r1_top_z)
    r1_corners_z1=True,  # include 4 corners of r=1 at z=1
    r2_top_z=3,          # r=2 orthogonal/bridge height
    z1_base_tp="stone",  # "stone" or "iron" for z=1 cantilevers
    stone_ram_d2=6.2,    # Euclidean distance from core for z=0 stone ram belt
    wood_ram_rings=(),   # Outer octagonal wood rings at z=0
    top_wood_cap=False,  # Wood sacrificial cap on top? (careful of fire!)
):
    cell_map = {}

    # 1. Core tower r=0: z = 2 .. r0_top_z
    for z in range(2, r0_top_z + 1):
        for x in (11, 12):
            for y in (11, 12):
                cell_map[(x, y, z)] = "stone"

    # 2. Minimal pillars at r=3 (z=0,1) + bridge at r=2 (z=1) to support r=1 at z=1!
    max_l1_bridge = 4 if r1_corners_z1 else 3 # at r=3: l1=3 is 8 cells, l1<=4 is 16 cells
    for x in range(8, 16):
        for y in range(8, 16):
            r = ring_of(x, y)
            d1 = l1_dist_core(x, y)
            if r == 3 and d1 <= max_l1_bridge:
                cell_map[(x, y, 0)] = "stone"
                cell_map[(x, y, 1)] = "stone"
                # Optional z=2 on r=3 orthogonal pillars to shield z=1 bridge?
                if r2_top_z >= 3 and d1 == 3:
                    cell_map[(x, y, 2)] = "stone"
            elif r == 2 and d1 <= (max_l1_bridge - 1):
                cell_map[(x, y, 1)] = z1_base_tp
                for z in range(2, r2_top_z + 1):
                    cell_map[(x, y, z)] = "stone"

    # 3. r=1 tight shell around core:
    for x in range(10, 14):
        for y in range(10, 14):
            if ring_of(x, y) == 1:
                d1 = l1_dist_core(x, y)
                if d1 == 1 or r1_corners_z1:
                    cell_map[(x, y, 1)] = z1_base_tp
                for z in range(2, r1_top_z + 1):
                    cell_map[(x, y, z)] = "stone"

    # 4. Euclidean z=0 stone ram shield (uniform thickness in ALL directions!)
    for x in range(24):
        for y in range(24):
            r = ring_of(x, y)
            de = euclid_dist_core(x, y)
            if r >= 3 and de <= stone_ram_d2 and (x, y, 0) not in cell_map:
                cell_map[(x, y, 0)] = "stone"

    # 5. Outer Euclidean wood ram belt (with firebreaks every 4th angle or checkerboard? No, radial firebreaks!)
    for d_lo, d_hi in wood_ram_rings:
        for x in range(24):
            for y in range(24):
                r = ring_of(x, y)
                de = euclid_dist_core(x, y)
                if r >= 5 and d_lo < de <= d_hi and (x, y, 0) not in cell_map:
                    # Put stone firebreak on axes x==11 or y==11 so wood clusters are isolated, or keep wood!
                    if x == 11 or y == 11:
                        cell_map[(x, y, 0)] = "stone"
                    else:
                        cell_map[(x, y, 0)] = "wood"

    cols = {}
    for (x, y, z), tp in cell_map.items():
        cols.setdefault((x, y), []).append((z, tp))

    def col_prio(xy):
        x, y = xy
        return (ring_of(x, y), round(euclid_dist_core(x, y), 3), x, y)

    blocks = []
    for (x, y) in sorted(cols.keys(), key=col_prio):
        for z, tp in sorted(cols[(x, y)]):
            blocks.append({"x": x, "y": y, "z": z, "type": tp})
    return blocks

configs = [
    ("lean_st_d6.2",       lambda: build_lean_fort(5, 4, True,  3, "stone", 6.2)),
    ("lean_st_d7.2",       lambda: build_lean_fort(5, 4, True,  3, "stone", 7.2)),
    ("lean_st_d8.2",       lambda: build_lean_fort(5, 4, True,  3, "stone", 8.2)),
    ("lean_st_d6.2_w9.5",  lambda: build_lean_fort(5, 4, True,  3, "stone", 6.2, [(6.2, 9.5)])),
    ("lean_st_d5.2_w10.2", lambda: build_lean_fort(5, 4, True,  3, "stone", 5.2, [(5.2, 10.2)])),
    ("lean_nocorn_d6.2_w", lambda: build_lean_fort(5, 4, False, 2, "stone", 6.2, [(6.2, 9.5)])),
    ("lean_iron1_d6.2_w",  lambda: build_lean_fort(5, 4, False, 3, "iron",  6.2, [(6.2, 9.5)])),
    ("lean_short_d6.2_w",  lambda: build_lean_fort(4, 3, True,  2, "stone", 6.2, [(6.2, 9.5)])),
    ("lean_vshort_d5.5_w", lambda: build_lean_fort(3, 3, False, 2, "stone", 5.5, [(5.5, 9.8)])),
]

best_mean = -1
best_blocks = None
best_name = ""

for name, fn in configs:
    try:
        b = fn()
        mean, se, cost, stats, _ = sim.evaluate_fort(b, sieges)
        print(f"{name:22s}: blk={len(b):3d} cost={cost:4d} res={1000-cost:4d} | mean={mean:.3f} +- {se:.3f} | {stats}")
        if mean > best_mean:
            best_mean = mean
            best_blocks = b
            best_name = name
    except Exception as e:
        print(f"{name:22s}: ERROR {e}")

if best_blocks:
    with open("fort.json", "w") as f:
        json.dump({"blocks": best_blocks}, f)
    print(f"\nSaved {best_name} (mean={best_mean:.3f}) to fort.json")
