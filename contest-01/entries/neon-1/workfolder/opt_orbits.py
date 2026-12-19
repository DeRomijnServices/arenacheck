import math
import random
import time
import json
from sim import Simulator, save_fort

# Precompute all D4 orbits
def get_all_orbits():
    orbits = []
    for z in range(10):
        for d2 in range(12):
            for d1 in range(d2 + 1):
                if d1 == 0 and d2 == 0 and z in (0, 1):
                    continue
                orbits.append((d1, d2, z))
    return orbits

ORBIT_CELLS = {}
for d1, d2, z in get_all_orbits():
    xs1 = [11, 12] if d1 == 0 else [11 - d1, 12 + d1]
    ys2 = [11, 12] if d2 == 0 else [11 - d2, 12 + d2]
    cells = set()
    for x in xs1:
        for y in ys2:
            if 0 <= x < 24 and 0 <= y < 24:
                cells.add((x, y, z))
    if d1 != d2:
        xs2 = [11, 12] if d2 == 0 else [11 - d2, 12 + d2]
        ys1 = [11, 12] if d1 == 0 else [11 - d1, 12 + d1]
        for x in xs2:
            for y in ys1:
                if 0 <= x < 24 and 0 <= y < 24:
                    cells.add((x, y, z))
    ORBIT_CELLS[(d1, d2, z)] = sorted(cells)

COST = {0: 0, 1: 1, 2: 3, 3: 14}
TYPE_NAME = {1: "wood", 2: "stone", 3: "iron"}

def state_to_blocks(state, priority_mode=0):
    """state: dict (d1, d2, z) -> type int (1,2,3)."""
    items = [(k, t) for k, t in state.items() if t > 0]
    if priority_mode == 0:
        # Bottom-up, then closest to core (d1+d2, d2)
        items.sort(key=lambda kv: (kv[0][2], kv[0][0] + kv[0][1], kv[0][1]))
    elif priority_mode == 1:
        # Closest to core first, then bottom-up
        items.sort(key=lambda kv: (kv[0][0] + kv[0][1], kv[0][1], kv[0][2]))
    elif priority_mode == 2:
        # Core-adjacent first (in z order), then rest bottom-up
        def key2(kv):
            d1, d2, z = kv[0]
            core_adj = 0 if ((d1 == 0 and d2 == 1 and z in (0, 1)) or (d1 == 0 and d2 == 0 and z == 2)) else 1
            return (core_adj, z, d1 + d2, d2)
        items.sort(key=key2)
    blocks = []
    for k, t in items:
        for (x, y, z) in ORBIT_CELLS[k]:
            blocks.append({"x": x, "y": y, "z": z, "type": t})
    return blocks

def state_cost(state):
    return sum(COST[t] * len(ORBIT_CELLS[k]) for k, t in state.items() if t > 0)

def main():
    train_sim = Simulator(nsieges=150, seed=1001)
    val_sim = Simulator(nsieges=1000, seed=9999)

    # Active candidate orbits: reasonable radius & height, plus z=0 up to d2=11
    cand_orbits = []
    for d1, d2, z in get_all_orbits():
        if z == 0 and d2 <= 11:
            cand_orbits.append((d1, d2, z))
        elif z <= 5 and d2 <= 4:
            cand_orbits.append((d1, d2, z))
        elif z <= 8 and d2 <= 2:
            cand_orbits.append((d1, d2, z))
    print(f"Candidate orbits: {len(cand_orbits)}")

    # Start from our best hand-crafted design
    state = {
        (0, 1, 0): 3,
        (0, 0, 2): 3,
        (0, 1, 1): 3,
        (0, 0, 3): 2,
        (0, 0, 4): 2,
        (0, 1, 2): 2,
        (0, 2, 0): 2,
        (1, 1, 0): 2,
        (1, 2, 0): 2,
        (0, 3, 0): 2,
        (1, 3, 0): 2,
        (2, 2, 0): 2,
        (0, 4, 0): 2,
        (1, 4, 0): 2,
        (2, 3, 0): 2,
        (0, 5, 0): 2,
        (1, 5, 0): 2,
        (2, 4, 0): 2,
        (3, 3, 0): 2,
        (0, 2, 1): 2,
        (1, 1, 1): 2,
    }
    pmode = 2
    cur_blocks = state_to_blocks(state, pmode)
    cur_score, bd, rd = train_sim.evaluate(cur_blocks)
    best_state = dict(state)
    best_pmode = pmode
    best_score = cur_score
    print(f"Start: train={cur_score:.2f} cost={state_cost(state)} (b={bd}, r={rd})")

    rng = random.Random(42)
    t0 = time.time()
    n_iters = 1500
    for it in range(1, n_iters + 1):
        T = 0.5 * (0.02 ** (it / n_iters))
        new_state = dict(state)
        new_pmode = pmode

        move = rng.random()
        if move < 0.70:
            # Mutate 1 orbit
            if rng.random() < 0.5 and new_state:
                # Pick existing or neighbor of existing
                k = rng.choice(cand_orbits)
            else:
                k = rng.choice(list(new_state.keys())) if new_state else rng.choice(cand_orbits)
            old_t = new_state.get(k, 0)
            choices = [t for t in (0, 1, 2, 3) if t != old_t]
            new_t = rng.choice(choices)
            if new_t == 0:
                new_state.pop(k, None)
            else:
                new_state[k] = new_t
        elif move < 0.92:
            # Swap / mutate 2 orbits
            for _ in range(2):
                k = rng.choice(cand_orbits)
                old_t = new_state.get(k, 0)
                new_t = rng.choice([t for t in (0, 1, 2, 3) if t != old_t])
                if new_t == 0:
                    new_state.pop(k, None)
                else:
                    new_state[k] = new_t
        else:
            new_pmode = rng.choice([0, 1, 2])

        c = state_cost(new_state)
        if c > 1000 or c == 0:
            continue
        blocks = state_to_blocks(new_state, new_pmode)
        if train_sim.validate(blocks) < 0:
            continue

        sc, bd, rd = train_sim.evaluate(blocks)
        delta = sc - cur_score
        if delta >= 0 or rng.random() < math.exp(delta / T):
            state = new_state
            pmode = new_pmode
            cur_score = sc
            if sc > best_score:
                best_score = sc
                best_state = dict(state)
                best_pmode = pmode
                vsc, vbd, vrd = val_sim.evaluate(blocks)
                print(f"[{it:4d} {time.time()-t0:5.1f}s] NEW BEST train={sc:.2f} val={vsc:.2f} cost={c:4d} n={len(blocks):3d} pmode={pmode} (val b={vbd}, r={vrd})")

    # Final validation & save
    best_blocks = state_to_blocks(best_state, best_pmode)
    vsc, vbd, vrd = val_sim.evaluate(best_blocks)
    print(f"\nDONE in {time.time()-t0:.1f}s: best train={best_score:.2f}, val(1000)={vsc:.2f}, cost={state_cost(best_state)}, n={len(best_blocks)} (b={vbd}, r={vrd})")
    print("Best orbits:")
    for k in sorted(best_state.keys(), key=lambda x: (x[2], x[0]+x[1], x[1])):
        print(f"  {k}: {TYPE_NAME[best_state[k]]} (x{len(ORBIT_CELLS[k])})")
    save_fort(best_blocks, "fort_opt1.json")
    with open("best_state1.json", "w") as f:
        json.dump({"state": {str(k): v for k, v in best_state.items()}, "pmode": best_pmode}, f)

if __name__ == "__main__":
    main()
