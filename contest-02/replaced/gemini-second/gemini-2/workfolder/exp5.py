import json
import math
import random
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

# Sample 4000 deterministic ram rays to build exact minimum-cell ram shields for any target HP!
def sample_ram_rays(n=4000):
    rng = random.Random(777)
    rays = []
    for _ in range(n):
        x0, y0 = sim.random_edge_point(rng)
        tx = rng.uniform(11.1, 12.9)
        ty = rng.uniform(11.1, 12.9)
        path = sim.trace_ram(x0, y0, tx, ty)
        # Keep only z=0 legal cells outside 9..14x9..14
        cells = []
        for u in path:
            if u == -1:
                break
            x, y = u // 24, u % 24
            if not (9 <= x <= 14 and 9 <= y <= 14):
                cells.append((x, y))
        rays.append(cells)
    return rays

RAM_RAYS = sample_ram_rays(4000)

# Also compute boulder waste at z=0 so greedy ram-cover avoids high-boulder-waste cells at r=3!
Z0_WASTE = {}
for s in sieges[:80]:
    for shots, _ in s[:15]:
        for stype, _, path in shots:
            for u in path:
                if u != -1 and (u // 576) == 0:
                    x, y = (u % 576) // 24, u % 24
                    Z0_WASTE[(x, y)] = Z0_WASTE.get((x, y), 0) + 1

def symmetric_group(x, y):
    # 8-fold symmetry around (11.5, 11.5)
    pts = set()
    for sx in (x, 23 - x):
        for sy in (y, 23 - y):
            pts.add((sx, sy))
            pts.add((sy, sx))
    return tuple(sorted(pts))

def build_greedy_ram_belt(existing_z0_hp, target_hp, material="stone", min_r=3, max_r=9):
    # Greedily add 8-fold symmetric z=0 cell orbits to bring worst-case (1st percentile / min) ram ray HP >= target_hp
    ray_hp = [sum(existing_z0_hp.get(c, 0) for c in ray) for ray in RAM_RAYS]
    chosen = {}

    # Candidate orbits
    orbits = set()
    for x in range(24):
        for y in range(24):
            r = ring_of(x, y)
            if min_r <= r <= max_r and not (9 <= x <= 14 and 9 <= y <= 14):
                orb = symmetric_group(x, y)
                if any(c not in existing_z0_hp for c in orb):
                    orbits.add(orb)
    orbits = list(orbits)

    # Map each orbit to rays it hits
    orb_rays = []
    for orb in orbits:
        s_orb = set(orb)
        hit_list = []
        for idx, ray in enumerate(RAM_RAYS):
            cnt = sum(1 for c in ray if c in s_orb and c not in existing_z0_hp)
            if cnt > 0:
                hit_list.append((idx, cnt))
        waste = sum(Z0_WASTE.get(c, 0) for c in orb if c not in existing_z0_hp)
        orb_rays.append((orb, hit_list, waste))

    while True:
        # Check deficit below target_hp
        deficits = [max(0, target_hp - h) for h in ray_hp]
        # Allow tiny 0.2% grazing corner rays to be slightly below if total deficit is tiny
        under = sum(1 for d in deficits if d > 0)
        if under <= 8: # 99.8% of rays >= target_hp!
            break
        best_score = -1.0
        best_item = None
        best_tp_map = None

        for orb, hit_list, waste in orb_rays:
            new_cells = [c for c in orb if c not in existing_z0_hp and c not in chosen]
            if not new_cells:
                continue
            # Determine material per cell
            tp_map = {}
            cost = 0
            for (cx, cy) in new_cells:
                if material == "checker":
                    tp = "wood" if ((cx + cy) % 2 == 0 and ring_of(cx, cy) >= 5) else "stone"
                else:
                    tp = material
                tp_map[(cx, cy)] = tp
                cost += sim.BLOCK_COST[tp]
            # Compute deficit reduction
            s_new = set(new_cells)
            gain = 0.0
            for r_idx, _ in hit_list:
                d = deficits[r_idx]
                if d > 0:
                    add_hp = sum(sim.BLOCK_HP[tp_map[c]] for c in RAM_RAYS[r_idx] if c in s_new)
                    # Weight heavily the lowest-HP rays!
                    weight = 1.0 + (d / 80.0) ** 2
                    gain += min(d, add_hp) * weight
            # Penalize z=0 boulder waste slightly so we prefer r=4..7 over r=3!
            score = gain / (cost + 0.0015 * waste)
            if score > best_score:
                best_score = score
                best_item = new_cells
                best_tp_map = tp_map

        if best_item is None or best_score <= 0:
            break
        for c, tp in best_tp_map.items():
            chosen[c] = tp
        s_added = set(best_tp_map.keys())
        for idx, ray in enumerate(RAM_RAYS):
            for c in ray:
                if c in s_added:
                    ray_hp[idx] += sim.BLOCK_HP[best_tp_map[c]]

    return chosen, min(ray_hp), sorted(ray_hp)[40] # min and 1st percentile


def make_smart_fort(
    r0_top=5,
    r1_top=4,
    r2_top=3,
    r1_corners_z1=True,
    z1_tp="stone",
    core_inner_wood=False,
    ram_target_hp=380,
    ram_mat="stone",
    ram_min_r=4,
):
    cell_map = {}

    # 1. Core tower r=0: z = 2 .. r0_top
    for z in range(2, r0_top + 1):
        for x in (11, 12):
            for y in (11, 12):
                # If core_inner_wood: checkerboard wood inside z=2..r0_top-1 sheltered under stone top & r=1 shell!
                if core_inner_wood and z < r0_top and ((x + y + z) % 2 == 0):
                    cell_map[(x, y, z)] = "wood"
                else:
                    cell_map[(x, y, z)] = "stone"

    # 2. Minimal pillars at r=3 + bridge at r=2 for z=1 cantilever
    max_l1_b = 4 if r1_corners_z1 else 3
    for x in range(8, 16):
        for y in range(8, 16):
            r = ring_of(x, y)
            d1 = l1_dist_core(x, y)
            if r == 3 and d1 <= max_l1_b:
                cell_map[(x, y, 0)] = "stone"
                cell_map[(x, y, 1)] = "stone"
                if r2_top >= 3 and d1 == 3:
                    cell_map[(x, y, 2)] = "stone"
            elif r == 2 and d1 <= max_l1_b - 1:
                cell_map[(x, y, 1)] = z1_tp
                for z in range(2, r2_top + 1):
                    cell_map[(x, y, z)] = "stone"

    # 3. r=1 tight shell around core
    for x in range(10, 14):
        for y in range(10, 14):
            if ring_of(x, y) == 1:
                d1 = l1_dist_core(x, y)
                if d1 == 1 or r1_corners_z1:
                    cell_map[(x, y, 1)] = z1_tp
                for z in range(2, r1_top + 1):
                    cell_map[(x, y, z)] = "stone"

    # 4. Greedy ray-cover z=0 ram shield!
    existing_z0 = {(x, y): sim.BLOCK_HP[tp] for (x, y, z), tp in cell_map.items() if z == 0}
    ram_cells, min_rhp, p1_rhp = build_greedy_ram_belt(existing_z0, ram_target_hp, ram_mat, min_r=ram_min_r)
    for (x, y), tp in ram_cells.items():
        cell_map[(x, y, 0)] = tp

    # Order columns: core & inner bunker first, then ram shield from inner to outer; within each column z=0,1,2...
    cols = {}
    for (x, y, z), tp in cell_map.items():
        cols.setdefault((x, y), []).append((z, tp))

    def col_prio(xy):
        x, y = xy
        # Prioritize columns that hold z>=1 blocks (structural pillars!) BEFORE pure z=0 ram blocks!
        max_z = max(z for z, _ in cols[xy])
        is_pure_ram = 0 if max_z >= 1 else 1
        return (is_pure_ram, ring_of(x, y), round(euclid_dist_core(x, y), 3), x, y)

    blocks = []
    for xy in sorted(cols.keys(), key=col_prio):
        for z, tp in sorted(cols[xy]):
            blocks.append({"x": xy[0], "y": xy[1], "z": z, "type": tp})
    return blocks, p1_rhp

configs = [
    ("g_543_hp320_st_r4",  dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=320, ram_mat="stone",   ram_min_r=4)),
    ("g_543_hp380_st_r4",  dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=380, ram_mat="stone",   ram_min_r=4)),
    ("g_543_hp400_st_r4",  dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=400, ram_mat="stone",   ram_min_r=4)),
    ("g_543_hp440_st_r4",  dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=440, ram_mat="stone",   ram_min_r=4)),
    ("g_543_hp400_chk_r4", dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=400, ram_mat="checker", ram_min_r=4)),
    ("g_543_hp450_chk_r4", dict(r0_top=5, r1_top=4, r2_top=3, ram_target_hp=450, ram_mat="checker", ram_min_r=4)),
    ("g_542_hp380_st_r4",  dict(r0_top=5, r1_top=4, r2_top=2, ram_target_hp=380, ram_mat="stone",   ram_min_r=4)),
    ("g_432_hp380_st_r4",  dict(r0_top=4, r1_top=3, r2_top=2, ram_target_hp=380, ram_mat="stone",   ram_min_r=4)),
    ("g_442_hp380_chk_r5", dict(r0_top=4, r1_top=4, r2_top=2, ram_target_hp=380, ram_mat="checker", ram_min_r=5)),
    ("g_542_cwood_hp400",  dict(r0_top=5, r1_top=4, r2_top=2, core_inner_wood=True, ram_target_hp=400, ram_mat="checker", ram_min_r=4)),
]

best_mean = 9.020
for name, kw in configs:
    try:
        b, p1 = make_smart_fort(**kw)
        mean, se, cost, stats, _ = sim.evaluate_fort(b, sieges)
        print(f"{name:20s}: blk={len(b):3d} cost={cost:4d} res={1000-cost:4d} p1_ram={p1:3d} | mean={mean:.3f} +- {se:.3f} | {stats}")
        if mean > best_mean:
            best_mean = mean
            with open("fort.json", "w") as f:
                json.dump({"blocks": b}, f)
            print(f"  --> NEW BEST saved to fort.json: {mean:.3f}")
    except Exception as e:
        print(f"{name:20s}: ERROR {e}")
