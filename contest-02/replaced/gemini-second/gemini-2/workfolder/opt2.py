import json
import random
import time
import sim

T0 = time.time()
# Use 120 train sieges (truncated to 20 waves and r<=9 cells for 4x speedup!) + 200 val sieges (full)
raw_train = [sim.generate_siege(30000 + i) for i in range(120)]
val_sieges = [sim.generate_siege(40000 + i) for i in range(200)]

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def euclid_dist_core(x, y):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return (dx * dx + dy * dy) ** 0.5

ALLOWED_U = {-1}
for z in range(10):
    for x in range(24):
        for y in range(24):
            if ring_of(x, y) <= 9:
                ALLOWED_U.add(sim.idx_of(x, y, z))

def compress_siege(s):
    out = []
    for shots, rams in s[:22]:
        c_shots = []
        for st, dmg, path in shots:
            cp = tuple(u for u in path if u in ALLOWED_U)
            if cp:
                c_shots.append((st, dmg, cp))
        c_rams = []
        for rd, path in rams:
            cp = tuple(u for u in path if u in ALLOWED_U)
            if cp:
                c_rams.append((rd, cp))
        out.append((c_shots, c_rams))
    return out

train_sieges = [compress_siege(s) for s in raw_train]
print(f"Prepared sieges in {time.time() - T0:.2f}s", flush=True)

def orbit_xy(x, y):
    pts = set()
    for sx in (x, 23 - x):
        for sy in (y, 23 - y):
            pts.add((sx, sy))
            pts.add((sy, sx))
    return tuple(sorted(pts))

CANON_XY = [(x, y) for x in range(12) for y in range(x + 1) if ring_of(x, y) <= 9]

def dict_to_ordered_blocks(cell_map, order_mode=0):
    cols = {}
    for (x, y, z), tp in cell_map.items():
        cols.setdefault((x, y), []).append((z, tp))

    if order_mode in (0, 1, 2):
        def col_key(xy):
            x, y = xy
            r = ring_of(x, y)
            de = round(euclid_dist_core(x, y), 3)
            max_z = max(z for z, _ in cols[xy])
            has_z0 = any(z == 0 for z, _ in cols[xy])
            if order_mode == 0:
                if r == 0: grp = 0
                elif r == 3 and has_z0 and max_z >= 1: grp = 1
                elif max_z >= 1: grp = 2
                else: grp = 3
                return (grp, r, de, x, y)
            elif order_mode == 1:
                # Interleave inner ram ring (r<=5) BEFORE outer bunker roofs? No, r=0, r=3 anchors, r=1, then z=0 inner r<=5, then r=2, then z=0 outer!
                if r == 0: grp = 0
                elif r == 3 and has_z0 and max_z >= 1: grp = 1
                elif r == 1: grp = 2
                elif max_z == 0 and de <= 5.2: grp = 3
                elif r == 2: grp = 4
                else: grp = 5
                return (grp, de, r, x, y)
            else:
                # Pure Euclidean distance from core!
                return (de, r, x, y)

        blocks = []
        for xy in sorted(cols.keys(), key=col_key):
            for z, tp in sorted(cols[xy]):
                blocks.append({"x": xy[0], "y": xy[1], "z": z, "type": tp})
        return blocks
    else:
        # Layer-interleaved repair order!
        # Repair ALL z=0, z=1, z=2 critical structural bases FIRST across the fort before spending coins on z=4,5,6 upper caps!
        items = []
        for (x, y, z), tp in cell_map.items():
            r = ring_of(x, y)
            de = round(euclid_dist_core(x, y), 3)
            if order_mode == 3:
                # Strictly z bottom-to-top, within z inner-to-outer! (Guarantees every lower layer is repaired before any upper cap!)
                prio = (0 if z <= 2 else 1, z, r, de, x, y)
            else:
                # Structural bases (z<=2 of bunker + inner ram de<=5.5) first, then upper bunker z>=3, then outer ram de>5.5!
                if r <= 3 and z <= 2: tier = 0
                elif z == 0 and de <= 5.5: tier = 1
                elif r <= 2 and z == 3: tier = 2
                elif z == 0: tier = 3
                else: tier = 4
                # NOTE: Must NEVER put (x,y,z) before (x,y,z-1)! Check!
                # For r<=3: z=0,1,2 are tier 0; z=3 is tier 2 (if r<=2) or tier 4 (if r==3); z>=4 is tier 4 -> strictly non-decreasing in z!
                prio = (tier, z, r, de, x, y)
            items.append((prio, x, y, z, tp))
        items.sort()
        return [{"x": x, "y": y, "z": z, "type": tp} for _, x, y, z, tp in items]

with open("fort.json") as f:
    start_blocks = json.load(f)["blocks"]

best_map = {(b["x"], b["y"], b["z"]): b["type"] for b in start_blocks}
best_mode = 0

def eval_fast(cmap, mode=0):
    blocks = dict_to_ordered_blocks(cmap, mode)
    try:
        fort = sim.CompiledFort(blocks)
    except ValueError:
        return -1.0, -1.0, 9999, blocks
    # Stage 1: first 30 sieges
    s30 = 0
    for i in range(30):
        s30 += sim.simulate_one(fort, train_sieges[i])
    m30 = s30 / 30.0
    return m30, fort, fort.cost, blocks

def eval_full_fort(fort, sieges, start_i=0, prev_sum=0):
    tot = prev_sum
    for i in range(start_i, len(sieges)):
        tot += sim.simulate_one(fort, sieges[i])
    return tot / len(sieges)

m30, f0, cur_cost, cur_blocks = eval_fast(best_map, best_mode)
cur_score = eval_full_fort(f0, train_sieges, 30, round(m30 * 30))
cur_m30 = m30
init_val = eval_full_fort(f0, val_sieges)
print(f"Init: cost={cur_cost} res={1000-cur_cost} train120={cur_score:.4f} val200={init_val:.4f}", flush=True)

# First test all 5 repair order modes on current best_map!
for mode in range(5):
    m30, f_m, c_m, b_m = eval_fast(best_map, mode)
    if m30 > 0:
        sc = eval_full_fort(f_m, train_sieges, 30, round(m30 * 30))
        vsc = eval_full_fort(f_m, val_sieges)
        print(f"  order_mode={mode}: train120={sc:.4f} val200={vsc:.4f}", flush=True)
        if sc > cur_score:
            cur_score = sc
            cur_m30 = m30
            best_mode = mode
            cur_blocks = b_m

ORBITS_3D = []
for (cx, cy) in CANON_XY:
    r = ring_of(cx, cy)
    if r == 0:
        for z in range(2, 9): ORBITS_3D.append((cx, cy, z))
    elif r <= 2:
        for z in range(1, 8): ORBITS_3D.append((cx, cy, z))
    elif r == 3:
        for z in range(0, 6): ORBITS_3D.append((cx, cy, z))
    elif r <= 9:
        ORBITS_3D.append((cx, cy, 0))
        if r == 4:
            for z in (1, 2, 3): ORBITS_3D.append((cx, cy, z))

OPTIONS = (None, "stone", "checker_ws", "wood", "iron")
rng = random.Random(2026)

DEADLINE = T0 + 52.0
evals_30 = 0
evals_120 = 0
improves = 0

for pass_idx in range(4):
    if time.time() >= DEADLINE:
        break
    order = list(ORBITS_3D)
    rng.shuffle(order)
    improved_in_pass = False
    for (cx, cy, z) in order:
        if time.time() >= DEADLINE:
            break
        pts = orbit_xy(cx, cy)
        old_vals = {p: best_map.get((p[0], p[1], z)) for p in pts}

        for opt in OPTIONS:
            changed = False
            for (px, py) in pts:
                if opt is None:
                    ntp = None
                elif opt == "checker_ws":
                    ntp = "wood" if ((px + py + z) % 2 == 0) else "stone"
                else:
                    ntp = opt
                if old_vals[(px, py)] != ntp:
                    changed = True
                if ntp is None:
                    best_map.pop((px, py, z), None)
                else:
                    best_map[(px, py, z)] = ntp
            if not changed:
                continue

            c_est = sum(sim.BLOCK_COST[tp] for tp in best_map.values())
            if c_est > 1000:
                continue

            evals_30 += 1
            m30, fort_c, c_c, b_c = eval_fast(best_map, best_mode)
            if m30 < 0 or m30 < cur_m30 - 0.25:
                continue

            evals_120 += 1
            sc = eval_full_fort(fort_c, train_sieges, 30, round(m30 * 30))
            if sc > cur_score + 1e-6 or (abs(sc - cur_score) <= 1e-6 and c_c < cur_cost):
                cur_score = sc
                cur_m30 = m30
                cur_cost = c_c
                cur_blocks = b_c
                improves += 1
                improved_in_pass = True
                old_vals = {p: best_map.get((p[0], p[1], z)) for p in pts}
                print(f"  [p{pass_idx} e{evals_30}/{evals_120}] BEST train120={cur_score:.4f} cost={cur_cost} res={1000-cur_cost} ({cx},{cy},z={z})->{opt}", flush=True)
            else:
                for (px, py), ov in old_vals.items():
                    if ov is None: best_map.pop((px, py, z), None)
                    else: best_map[(px, py, z)] = ov

        for (px, py), ov in old_vals.items():
            if ov is None: best_map.pop((px, py, z), None)
            else: best_map[(px, py, z)] = ov

    if not improved_in_pass:
        print(f"Converged after pass {pass_idx}!", flush=True)
        break

# Re-test all 5 repair order modes on final best_map!
best_final_val = -1.0
best_final_blocks = None
best_final_cost = 0
best_final_mode = best_mode

for mode in range(5):
    blocks = dict_to_ordered_blocks(best_map, mode)
    fort = sim.CompiledFort(blocks)
    tr = eval_full_fort(fort, train_sieges)
    va = eval_full_fort(fort, val_sieges)
    comb = (120 * tr + 200 * va) / 320.0
    print(f"Final mode {mode}: cost={fort.cost} train120={tr:.4f} val200={va:.4f} comb320={comb:.4f}", flush=True)
    if comb > best_final_val:
        best_final_val = comb
        best_final_blocks = blocks
        best_final_cost = fort.cost
        best_final_mode = mode

# Compare against previous fort.json on the exact same 320 sieges!
prev_fort = sim.CompiledFort(start_blocks)
prev_comb = (120 * eval_full_fort(prev_fort, train_sieges) + 200 * eval_full_fort(prev_fort, val_sieges)) / 320.0
print(f"\nSummary ({time.time()-T0:.1f}s, {evals_30} fast / {evals_120} full evals, {improves} steps): prev_comb320={prev_comb:.4f} -> new_comb320={best_final_val:.4f} (mode={best_final_mode}, cost={best_final_cost}, res={1000-best_final_cost})", flush=True)

if best_final_val > prev_comb:
    with open("fort.json", "w") as f:
        json.dump({"blocks": best_final_blocks}, f)
    print("UPDATED fort.json with new best!", flush=True)
