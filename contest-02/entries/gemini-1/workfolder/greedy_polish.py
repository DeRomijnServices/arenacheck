import json
import math
import time
import sim_lib

t0 = time.time()
sim_lib.init_sieges(800, 20261222)

# Build D4 orbits for relevant space: (dx<=11, z==0) and (dx<=4, z<=7)
orbits = []
for dx in range(12):
    for dy in range(dx + 1):
        pts = []
        for x in (11 - dx, 12 + dx):
            for y in (11 - dy, 12 + dy):
                pts.append((x, y))
                if dx != dy:
                    pts.append((y, x))
        pts = sorted(set(pts))
        max_z = 7 if dx <= 4 else 1
        for z in range(max_z):
            if dx == 0 and dy == 0 and z <= 1:
                continue
            if z == 0 and dx <= 2 and dy <= 2:
                continue
            orbits.append((math.hypot(dx, dy), z, dx, dy, pts))

# Sort orbits inner-to-outer, bottom-up z
orbits.sort(key=lambda it: (it[0], it[1], it[2], it[3]))
print(f"Relevant orbits: {len(orbits)} | init time: {time.time() - t0:.2f}s")

# Load current fort.json into cell -> (type, prio)
with open("fort.json") as f:
    cur_list = json.load(f)["blocks"]

tmap = {"wood": 1, "stone": 2, "iron": 3}
cur_blocks = [(b["x"], b["y"], b["z"], tmap[b["type"]]) for b in cur_list]
best_sc = sim_lib.evaluate(cur_blocks, 800)
print(f"Loaded fort.json: cost={sim_lib.total_cost(cur_blocks)} score(800)={best_sc:.4f}")

# Infer state of each orbit from cur_blocks
grid = {(x, y, z): t for (x, y, z, t) in cur_blocks}
states = []
# States: 0=empty, 1=wood, 2=stone, 3=iron, 4=cb_wood_empty, 5=cb_wood_stone
for ed, z, dx, dy, pts in orbits:
    vals = [grid.get((x, y, z), 0) for (x, y) in pts]
    if all(v == vals[0] for v in vals):
        states.append(vals[0])
    else:
        states.append(4 if 2 not in vals else 5)


def decode(st_list, ram_prio_mode=0):
    # ram_prio_mode: 0 = pure edist, 1 = dome + inner stone ram first, outer wood ram last!
    raw = []
    for idx, st in enumerate(st_list):
        if st == 0:
            continue
        ed, z, dx, dy, pts = orbits[idx]
        for x, y in pts:
            par = (x + y + z) & 1
            if st <= 3:
                bt = st
            elif st == 4:
                bt = 1 if par == 0 else 0
            elif st == 5:
                bt = 1 if par == 0 else 2
            if bt == 0:
                continue
            if ram_prio_mode == 1 and z == 0 and bt == 1 and ed > 4.5:
                p = 1000.0 + ed
            elif ram_prio_mode == 2 and z == 1 and dx <= 2 and dy <= 2:
                # Overhangs can't be repaired anyway, put at end so walk skips faster (no effect on coins, clean)
                p = 2000.0 + ed
            else:
                p = ed * 10.0 + z * 0.1
            raw.append((x, y, z, bt, p))

    # Enforce ascending z within every (x, y) column!
    by_col = {}
    for x, y, z, bt, p in raw:
        by_col.setdefault((x, y), []).append([z, bt, p])
    final = []
    for (x, y), items in by_col.items():
        items.sort(key=lambda a: a[0])
        prev_p = -1e9
        for z, bt, p in items:
            if p <= prev_p:
                p = prev_p + 0.01
            prev_p = p
            final.append((p, z, x, y, bt))
    final.sort()
    return [(x, y, z, bt) for (p, z, x, y, bt) in final]


# Test priority modes first
best_pmode = 0
for pm in [0, 1]:
    b = decode(states, pm)
    if sim_lib.total_cost(b) <= 1000 and sim_lib.validate(b) == 0:
        sc = sim_lib.evaluate(b, 800)
        print(f"prio_mode={pm} -> {sc:.4f}")
        if sc > best_sc:
            best_sc = sc
            best_pmode = pm
            cur_blocks = b
            sim_lib.save_fort(cur_blocks, "fort.json")

# Run greedy coordinate ascent passes over all 175 relevant orbits!
for rnd in range(4):
    if time.time() - t0 > 15.0:
        break
    improved = 0
    for i in range(len(orbits)):
        if time.time() - t0 > 15.0:
            break
        old_s = states[i]
        ed, z, dx, dy, _ = orbits[i]
        cand_states = [0, 1, 2, 4, 5] if (z >= 3 or dx >= 4) else [0, 1, 2, 3, 4, 5]
        for ns in cand_states:
            if ns == old_s:
                continue
            states[i] = ns
            b = decode(states, best_pmode)
            c = sim_lib.total_cost(b)
            if c <= 1000 and sim_lib.validate(b) == 0:
                sc = sim_lib.evaluate(b, 800)
                if sc > best_sc + 0.003:
                    best_sc = sc
                    old_s = ns
                    cur_blocks = b
                    improved += 1
                    sim_lib.save_fort(cur_blocks, "fort.json")
                    print(f"[{time.time()-t0:.1f}s R{rnd}] orbit(dx={dx},dy={dy},z={z})->{ns} | cost={c}(rep={1000-c}) sc={best_sc:.4f}")
        states[i] = old_s
    print(f"Round {rnd} done: improved={improved} best={best_sc:.4f}")
    if improved == 0:
        break

# Diagnostic on final
import ctypes
sim_lib._lib.diagnose_fort.argtypes = [
    ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.c_int,
]
n, xs, ys, zs, ts = sim_lib.to_arrays(cur_blocks)
sim_lib._lib.diagnose_fort(n, xs, ys, zs, ts, 800)
