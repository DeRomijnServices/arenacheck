import json
import math
import random
import time
from sim import generate_siege, validate_fort, compute_supported, is_core, COST
from fastsim import FastEvaluator

# Build D4 symmetry orbits (i, j, z) for 0 <= i <= j <= 11, 0 <= z <= 8
ORBITS = []
ORBIT_CELLS = []
for i in range(12):
    for j in range(i, 12):
        for z in range(9):
            if i == 0 and j == 0 and z <= 1:
                continue  # core
            if j <= 2 and z == 0:
                continue  # forbidden ground 9..14 x 9..14
            cells = []
            for x in range(24):
                for y in range(24):
                    ax = int(abs(x - 11.5) - 0.5)
                    ay = int(abs(y - 11.5) - 0.5)
                    if (ax == i and ay == j) or (ax == j and ay == i):
                        cells.append((x, y, z))
            ORBITS.append((i, j, z))
            ORBIT_CELLS.append(cells)

N_ORBITS = len(ORBITS)
ORBIT_IDX = {orb: idx for idx, orb in enumerate(ORBITS)}

# States:
# 0: empty
# 1: wood
# 2: stone
# 3: iron
# 4: checker wood/stone ((x+y+z)%2 == 0 -> wood else stone)
# 5: checker empty/wood at z==0 ((x+y)%2 == 0 -> wood else empty)


def state_to_blocks_dict(state):
    b = {}
    for idx, st in enumerate(state):
        if st == 0:
            continue
        cells = ORBIT_CELLS[idx]
        if st == 1:
            for c in cells: b[c] = "wood"
        elif st == 2:
            for c in cells: b[c] = "stone"
        elif st == 3:
            for c in cells: b[c] = "iron"
        elif st == 4:
            for c in cells:
                b[c] = "wood" if (c[0] + c[1] + c[2]) % 2 == 0 else "stone"
        elif st == 5:
            for c in cells:
                if (c[0] + c[1]) % 2 == 0:
                    b[c] = "wood"
    return b


def col_prio(x, y):
    dmax = max(abs(x - 11.5), abs(y - 11.5))
    dmin = min(abs(x - 11.5), abs(y - 11.5))
    if dmax == 0.5:
        return (0, 0.0)
    if dmax <= 2.5:
        return (1, dmax + 0.5 * dmin)
    if dmax == 3.5:
        return (2, dmin)
    return (3, dmin * 12.0 + dmax)


def build_ordered_blocks(b_dict):
    # Check cost <= 1000
    cost = 0
    for t in b_dict.values():
        cost += COST[t]
        if cost > 1000:
            return None, cost
    # Check support fast
    cells_set = set(b_dict.keys())
    sup = compute_supported(cells_set)
    if len(sup) != len(cells_set):
        return None, cost
    items = sorted(b_dict.items(), key=lambda kv: (col_prio(kv[0][0], kv[0][1]), kv[0][2]))
    ob = [(x, y, z, t) for (x, y, z), t in items]
    return ob, cost


def seed_canopy_v1():
    st = [0] * N_ORBITS
    # Core top z=2..5
    for z in range(2, 6):
        st[ORBIT_IDX[(0, 0, z)]] = 2
    # r=3.5 wall z=0..3 (corners z=0..2)
    for i in range(4):
        h = 4 if i <= 2 else 3
        for z in range(h):
            st[ORBIT_IDX[(i, 3, z)]] = 2
    # Canopy z=2 across 9..14, plus z=1 under-layer!
    for i in range(3):
        for j in range(i, 3):
            if i == 0 and j == 0:
                continue
            st[ORBIT_IDX[(i, j, 1)]] = 1  # wood subfloor at z=1 so z=2 is repairable!
            st[ORBIT_IDX[(i, j, 2)]] = 2
            if j == 1:
                st[ORBIT_IDX[(i, j, 3)]] = 2
    # Compact ram belt r=4..7
    for j in range(4, 8):
        for i in range(j + 1):
            st[ORBIT_IDX[(i, j, 0)]] = 2 if i <= 1 else 1
    return st


def seed_high_repair():
    st = [0] * N_ORBITS
    # Tight cheap fort with ~450 repair coins!
    for z in range(2, 5):
        st[ORBIT_IDX[(0, 0, z)]] = 2
    for i in range(4):
        for z in range(3):
            st[ORBIT_IDX[(i, 3, z)]] = 4 if z < 2 else 2
    for i in range(3):
        for j in range(i, 3):
            if i == 0 and j == 0:
                continue
            st[ORBIT_IDX[(i, j, 1)]] = 1
            st[ORBIT_IDX[(i, j, 2)]] = 2
    for j in range(4, 8):
        for i in range(j + 1):
            st[ORBIT_IDX[(i, j, 0)]] = 2 if i == 0 else 1
    return st


if __name__ == "__main__":
    t_start = time.time()
    train_sieges = [generate_siege(8000 + i) for i in range(60)]
    val_sieges = [generate_siege(9000 + i) for i in range(200)]
    fe_train = FastEvaluator(train_sieges)
    fe_val = FastEvaluator(val_sieges)

    best_global_val = -1.0
    best_global_state = None

    for seed_name, init_st in [("canopy_subfloor", seed_canopy_v1()), ("high_repair", seed_high_repair())]:
        st = list(init_st)
        b = state_to_blocks_dict(st)
        ob, cost = build_ordered_blocks(b)
        if ob is None:
            print(f"Seed {seed_name} invalid (cost={cost})")
            continue
        cur_score = fe_train.eval_blocks(ob)
        val_score = fe_val.eval_blocks(ob)
        print(f"Start [{seed_name}]: train={cur_score:.3f}, val={val_score:.3f}, cost={cost}, rep={1000-cost}")
        if val_score > best_global_val:
            best_global_val = val_score
            best_global_state = list(st)

        rng = random.Random(42)
        best_st = list(st)
        best_tr = cur_score

        # Active candidate orbits: j <= 10 and (z == 0 or (j <= 5 and z <= 7))
        cand_indices = [
            idx for idx, (i, j, z) in enumerate(ORBITS)
            if j <= 10 and (z == 0 or (j <= 5 and z <= 7))
        ]

        steps = 2200
        accepts = 0
        for step in range(steps):
            T = 0.25 * ((0.01 / 0.25) ** (step / steps))
            new_st = list(st)
            r_op = rng.random()
            if r_op < 0.65:
                # Single orbit mutation
                idx = rng.choice(cand_indices)
                _, _, z = ORBITS[idx]
                choices = [0, 1, 2, 3, 4, 5] if z == 0 else [0, 1, 2, 3, 4]
                new_st[idx] = rng.choice(choices)
            elif r_op < 0.90:
                # Two-orbit swap/mutation (allows shifting budget from one place to another!)
                idx1 = rng.choice(cand_indices)
                idx2 = rng.choice(cand_indices)
                new_st[idx1] = rng.choice([0, 0, 1, 2, 4])
                _, _, z2 = ORBITS[idx2]
                new_st[idx2] = rng.choice([0, 1, 2, 3, 4, 5] if z2 == 0 else [0, 1, 2, 3, 4])
            else:
                # Column shift: add/remove top of a column (i, j)
                i = rng.randint(0, 4)
                j = rng.randint(i, 4)
                z = rng.randint(1, 6)
                if (i, j, z) in ORBIT_IDX:
                    idx = ORBIT_IDX[(i, j, z)]
                    new_st[idx] = 0 if new_st[idx] != 0 else rng.choice([1, 2, 4])

            if new_st == st:
                continue
            nb = state_to_blocks_dict(new_st)
            nob, ncost = build_ordered_blocks(nb)
            if nob is None:
                continue
            nscore = fe_train.eval_blocks(nob)
            delta = nscore - cur_score
            if delta >= 0 or rng.random() < math.exp(delta / T):
                st = new_st
                cur_score = nscore
                accepts += 1
                if nscore > best_tr:
                    best_tr = nscore
                    best_st = list(new_st)
                    vscore = fe_val.eval_blocks(nob)
                    print(f"  [{seed_name} step {step:4d}] NEW BEST train={best_tr:.3f} val={vscore:.3f} cost={ncost} rep={1000-ncost}")
                    if vscore > best_global_val:
                        best_global_val = vscore
                        best_global_state = list(new_st)
                        fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for x, y, z, t in nob]}
                        ok, msg = validate_fort(fort)
                        assert ok, msg
                        with open("best_opt.json", "w") as f:
                            json.dump(fort, f)

        print(f"Done [{seed_name}] in {time.time()-t_start:.1f}s (accepts={accepts}), best_tr={best_tr:.3f}")
    print(f"GLOBAL BEST 200-siege val = {best_global_val:.3f}")
