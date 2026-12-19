import math
import random
import time
import json
from sim import eval_blocks, save_fort

# Candidate symmetry classes (dx, dy, z) with 0 <= dx <= dy
CLASSES = []
# z = 0: up to radius 9
for dx in range(10):
    for dy in range(dx, 10):
        if dx == 0 and dy == 0:
            continue
        if math.hypot(dx, dy) <= 9.2:
            CLASSES.append((dx, dy, 0))
# z = 1..5: up to radius 4
for z in range(1, 6):
    for dx in range(5):
        for dy in range(dx, 5):
            if dx == 0 and dy == 0 and z <= 1:
                continue
            if math.hypot(dx, dy) <= 4.3:
                CLASSES.append((dx, dy, z))

print(f"Total symmetry classes: {len(CLASSES)}")

# Materials: None, 'wood', 'stone', 'iron', 'check_ws' (wood/stone checkerboard)
MATS = [None, "wood", "stone", "iron", "check_ws"]

def build_blocks(state, order_mode=0):
    grid = {}
    for (dx, dy, z), mat in state.items():
        if mat is None:
            continue
        # Generate all symmetric (x, y) for (dx, dy)
        coords = set()
        for s1, s2 in [(dx, dy), (dy, dx)]:
            xs = [11, 12] if s1 == 0 else [11 - s1, 12 + s1]
            ys = [11, 12] if s2 == 0 else [11 - s2, 12 + s2]
            for x in xs:
                for y in ys:
                    if 0 <= x < 24 and 0 <= y < 24:
                        coords.add((x, y))
        for x, y in coords:
            if mat == "check_ws":
                t = "wood" if (x + y + z) % 2 == 0 else "stone"
            else:
                t = mat
            grid[(x, y, z)] = t

    # Sort blocks for repair priority (always bottom-up per column!)
    # order_mode 0: closest to core first, then z ascending
    # order_mode 1: core roof first, then z=0..1 inner, then outer
    def key_fn(item):
        (x, y, z), t = item
        d1 = max(0, 11 - x, x - 12)
        d2 = max(0, 11 - y, y - 12)
        dist = math.hypot(d1, d2)
        if order_mode == 0:
            return (round(dist, 2), z, x, y)
        else:
            # Core roof (dist==0) first, then ring 1, then z=0 anti-ram, then rest
            grp = 0 if dist == 0 else (1 if dist <= 1.05 else (2 if z == 0 else 3))
            return (grp, round(dist, 2), z, x, y)

    return [{"x": x, "y": y, "z": z, "type": t}
            for (x, y, z), t in sorted(grid.items(), key=key_fn)]

def init_state():
    st = {}
    # Start from our 10.02-wave design
    for dx in range(6):
        for dy in range(dx, 6):
            if dx == 0 and dy == 0: continue
            dist = math.hypot(dx, dy)
            if dist <= 5.05:
                st[(dx, dy, 0)] = "iron" if dist <= 1.05 else "stone"
    st[(0, 1, 1)] = "iron"
    st[(0, 0, 2)] = "iron"
    st[(0, 1, 2)] = "iron"
    st[(0, 0, 3)] = "iron"
    return st

def optimize(seconds=45):
    rng = random.Random(777)
    cur = init_state()
    cur_blocks = build_blocks(cur)
    cur_res = eval_blocks(cur_blocks, n_sieges=250, seed=10001)
    best = dict(cur)
    best_score = cur_res["mean"]
    print(f"Start: {best_score:.2f} ±{cur_res['se']:.2f} cost={cur_res['cost']} ramD={cur_res['ram_death_frac']:.2f} coins={cur_res['avg_coins_left']:.1f}")

    t0 = time.time()
    iters = 0
    accepts = 0
    # Phase 1: Greedy coordinate ascent + random multi-class moves
    while time.time() - t0 < seconds:
        iters += 1
        cand = dict(cur)
        # 75% single class change, 25% two-class change (e.g., trade one class for another)
        n_mut = 1 if rng.random() < 0.75 else 2
        for _ in range(n_mut):
            # Bias toward active classes or neighbors of active classes
            if rng.random() < 0.6 and cand:
                c = rng.choice(CLASSES[:80])
            else:
                c = rng.choice(CLASSES)
            old_m = cand.get(c, None)
            new_m = rng.choice([m for m in MATS if m != old_m])
            if new_m is None:
                cand.pop(c, None)
            else:
                cand[c] = new_m

        blocks = build_blocks(cand)
        cost = sum({"wood": 1, "stone": 3, "iron": 14}[b["type"]] for b in blocks)
        if cost > 1000 or cost == 0:
            continue
        res = eval_blocks(blocks, n_sieges=250, seed=10001)
        if res["mean"] < 0:  # invalid support
            continue

        # Accept if better (or tiny SA temp early)
        frac = (time.time() - t0) / seconds
        temp = 0.25 * (1.0 - frac)
        diff = res["mean"] - cur_res["mean"]
        if diff > 0 or (temp > 0.01 and rng.random() < math.exp(diff / temp)):
            cur = cand
            cur_res = res
            accepts += 1
            if res["mean"] > best_score + 0.01:
                best = dict(cand)
                best_score = res["mean"]
                # Verify on fresh seeds
                v = eval_blocks(blocks, n_sieges=1000, seed=99999)
                print(f"[{time.time()-t0:4.1f}s it={iters:4d}] train={best_score:5.2f} | val1000={v['mean']:5.2f} ±{v['se']:.2f} | cost={v['cost']:3d} | ramD={v['ram_death_frac']:.2f} | coins={v['avg_coins_left']:5.1f} | burn={v['avg_burned']:.1f} | col={v['avg_collapsed']:.1f}")

    print(f"Done {iters} iters, {accepts} accepts.")
    # Print best design
    print("\nBest classes:")
    for k in sorted(best.keys(), key=lambda x: (x[2], x[0], x[1])):
        print(f"  {k}: {best[k]}")
    best_blocks = build_blocks(best)
    v = eval_blocks(best_blocks, n_sieges=3000, seed=54321)
    print(f"\nFinal 3000-siege validation: {v['mean']:.2f} ±{v['se']:.2f} | cost={v['cost']} | ramD={v['ram_death_frac']:.2f} | coins={v['avg_coins_left']:.1f} | burn={v['avg_burned']:.1f} | col={v['avg_collapsed']:.1f}")
    save_fort(best_blocks, "fort_opt1.json")

if __name__ == "__main__":
    optimize(45)
