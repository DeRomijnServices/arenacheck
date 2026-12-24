import json
import random
import time
import sim

t_start = time.time()
train_sieges = [sim.generate_siege(10000 + i) for i in range(100)]
val_sieges   = [sim.generate_siege(20000 + i) for i in range(250)]
print(f"Generated 350 sieges in {time.time() - t_start:.2f}s", flush=True)

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def euclid_dist_core(x, y):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return (dx * dx + dy * dy) ** 0.5

def orbit_xy(x, y):
    pts = set()
    for sx in (x, 23 - x):
        for sy in (y, 23 - y):
            pts.add((sx, sy))
            pts.add((sy, sx))
    return tuple(sorted(pts))

# Collect all canonical (x, y) representatives with 0 <= y <= x <= 11
CANON_XY = []
for x in range(12):
    for y in range(x + 1):
        if ring_of(x, y) <= 10:
            CANON_XY.append((x, y))

def dict_to_ordered_blocks(cell_map):
    # Order for optimal repair:
    # 1) Columns that support z>=1 (anchors at r=3, core at r=0, inner bunker r=1, r=2) ordered by structural importance
    # 2) Pure z=0 ram shield ordered from inner to outer ring
    # Within EVERY column (x, y), z MUST be strictly ascending so bottom-up repair works in one single pass!
    cols = {}
    for (x, y, z), tp in cell_map.items():
        cols.setdefault((x, y), []).append((z, tp))

    def col_key(xy):
        x, y = xy
        r = ring_of(x, y)
        max_z = max(z for z, _ in cols[xy])
        has_z0 = any(z == 0 for z, _ in cols[xy])
        # Group 0: Core top (r == 0)
        # Group 1: r == 3 structural anchor columns (has_z0 and max_z >= 1) -> keep overhangs alive!
        # Group 2: r == 1, 2 bunker columns
        # Group 3: pure z == 0 ram columns (inner to outer)
        if r == 0:
            grp = 0
        elif r == 3 and has_z0 and max_z >= 1:
            grp = 1
        elif max_z >= 1:
            grp = 2
        else:
            grp = 3
        return (grp, r, round(euclid_dist_core(x, y), 3), x, y)

    blocks = []
    for xy in sorted(cols.keys(), key=col_key):
        for z, tp in sorted(cols[xy]):
            blocks.append({"x": xy[0], "y": xy[1], "z": z, "type": tp})
    return blocks

# Load current best fort.json as starting point
with open("fort.json") as f:
    init_blocks = json.load(f)["blocks"]

best_map = {(b["x"], b["y"], b["z"]): b["type"] for b in init_blocks}

def eval_map(cmap, sieges):
    blocks = dict_to_ordered_blocks(cmap)
    try:
        fort = sim.CompiledFort(blocks)
    except ValueError:
        return -1.0, 9999, blocks
    tot = 0
    for s in sieges:
        tot += sim.simulate_one(fort, s)
    return tot / len(sieges), fort.cost, blocks

cur_score, cur_cost, cur_blocks = eval_map(best_map, train_sieges)
val_score, _, _ = eval_map(best_map, val_sieges)
print(f"Start: cost={cur_cost} train={cur_score:.3f} val={val_score:.3f}", flush=True)

# First test explicit structural hypotheses around best_map:
candidates = []

# Hypothesis 1: Vary initial cost / reserve by trimming outer ram orbits + testing iron on key z=1 / z=2 orbits + taller core/r1!
for de_cut in (5.8, 6.1, 6.4, 6.8, 7.1, 7.4):
    for r0_h in (4, 5, 6, 7):
        for r1_h in (3, 4, 5):
            for r1_z1_tp in ("stone", "iron"):
                m = {}
                # Core tower
                for z in range(2, r0_h + 1):
                    for x, y in orbit_xy(11, 11):
                        m[(x, y, z)] = "stone"
                # r=3 anchors + r=2 bridge + r=1 bunker
                for (cx, cy) in [(8, 11), (8, 10)]:
                    for x, y in orbit_xy(cx, cy):
                        m[(x, y, 0)] = "stone"
                        m[(x, y, 1)] = "stone"
                        if cx == 8 and cy == 11:
                            m[(x, y, 2)] = "stone"
                for (cx, cy) in [(9, 11), (9, 10)]:
                    for x, y in orbit_xy(cx, cy):
                        m[(x, y, 1)] = "stone"
                        m[(x, y, 2)] = "stone"
                        if r1_h >= 4:
                            m[(x, y, 3)] = "stone"
                for (cx, cy) in [(10, 11), (10, 10)]:
                    for x, y in orbit_xy(cx, cy):
                        m[(x, y, 1)] = r1_z1_tp if (cx == 10 and cy == 11) else "stone"
                        for z in range(2, r1_h + 1):
                            m[(x, y, z)] = "stone"
                # Ram belt
                for (cx, cy) in CANON_XY:
                    r = ring_of(cx, cy)
                    de = euclid_dist_core(cx, cy)
                    if r >= 3 and de <= de_cut:
                        for x, y in orbit_xy(cx, cy):
                            if (x, y, 0) not in m:
                                m[(x, y, 0)] = "stone"
                # Quick cost precheck
                c = sum(sim.BLOCK_COST[tp] for tp in m.values())
                if 500 <= c <= 960:
                    candidates.append(m)

print(f"Grid search over {len(candidates)} structured candidates...", flush=True)
top_cands = []
for m in candidates:
    sc, c, _ = eval_map(m, train_sieges[:50])
    if sc > 0:
        top_cands.append((sc, c, m))

top_cands.sort(key=lambda x: x[0], reverse=True)
for sc50, c, m in top_cands[:8]:
    sc100, _, b = eval_map(m, train_sieges)
    print(f"  grid cand cost={c:4d} res={1000-c:3d} train50={sc50:.3f} train100={sc100:.3f}", flush=True)
    if sc100 > cur_score:
        cur_score = sc100
        cur_cost = c
        best_map = dict(m)
        cur_blocks = b

# Now run systematic coordinate hill-climbing + simulated annealing over ALL 3D D4 orbits (cx, cy, z) -> {None, "wood", "stone", "iron"}!
# Important: for wood, also allow checkerboard wood on an orbit ((x+y+z)%2==0 wood, else stone) so fire pots NEVER chain-burn!
rng = random.Random(42)

# Active search space of canonical (cx, cy, z)
ORBITS_3D = []
for (cx, cy) in CANON_XY:
    r = ring_of(cx, cy)
    if r == 0:
        for z in range(2, 9):
            ORBITS_3D.append((cx, cy, z))
    elif r <= 2:
        for z in range(1, 8):
            ORBITS_3D.append((cx, cy, z))
    elif r == 3:
        for z in range(0, 6):
            ORBITS_3D.append((cx, cy, z))
    elif r <= 9:
        ORBITS_3D.append((cx, cy, 0))
        if r == 4:
            ORBITS_3D.append((cx, cy, 1))
            ORBITS_3D.append((cx, cy, 2))

OPTIONS = (None, "stone", "wood", "checker_ws", "iron")

print(f"\nStarting orbit coordinate hill-climb over {len(ORBITS_3D)} 3D orbits (budget time 45s)...", flush=True)
t_end = time.time() + 45.0
iters = 0
improves = 0

while time.time() < t_end:
    order = list(ORBITS_3D)
    rng.shuffle(order)
    improved_pass = False
    for (cx, cy, z) in order:
        if time.time() >= t_end:
            break
        pts = orbit_xy(cx, cy)
        # Save current state on pts
        old_vals = {p: best_map.get((p[0], p[1], z)) for p in pts}

        for opt in OPTIONS:
            # Apply opt
            changed = False
            for (px, py) in pts:
                if opt is None:
                    new_tp = None
                elif opt == "checker_ws":
                    new_tp = "wood" if ((px + py + z) % 2 == 0) else "stone"
                else:
                    new_tp = opt
                if old_vals[(px, py)] != new_tp:
                    changed = True
                if new_tp is None:
                    best_map.pop((px, py, z), None)
                else:
                    best_map[(px, py, z)] = new_tp
            if not changed:
                continue

            # Fast cost filter
            c_est = sum(sim.BLOCK_COST[tp] for tp in best_map.values())
            if c_est > 1000:
                continue

            iters += 1
            sc, c, b = eval_map(best_map, train_sieges)
            if sc > cur_score + 1e-6 or (abs(sc - cur_score) <= 1e-6 and c < cur_cost):
                cur_score = sc
                cur_cost = c
                cur_blocks = b
                improves += 1
                improved_pass = True
                old_vals = {p: best_map.get((p[0], p[1], z)) for p in pts}
                print(f"  [iter {iters}] NEW BEST train={cur_score:.3f} cost={cur_cost} res={1000-cur_cost} ({cx},{cy},z={z}) -> {opt}", flush=True)
            else:
                # Revert
                for (px, py), ov in old_vals.items():
                    if ov is None:
                        best_map.pop((px, py, z), None)
                    else:
                        best_map[(px, py, z)] = ov
        # Make sure reverted cleanly to best
        for (px, py), ov in old_vals.items():
            if ov is None:
                best_map.pop((px, py, z), None)
            else:
                best_map[(px, py, z)] = ov
    if not improved_pass:
        break

new_val_score, final_cost, final_blocks = eval_map(best_map, val_sieges)
print(f"\nDone {iters} evals, {improves} improvements. Final cost={final_cost}, reserve={1000-final_cost}, train={cur_score:.3f}, val={new_val_score:.3f} (was {val_score:.3f})", flush=True)

if new_val_score > val_score:
    with open("fort.json", "w") as f:
        json.dump({"blocks": final_blocks}, f)
    print("Saved improved fort.json!", flush=True)
