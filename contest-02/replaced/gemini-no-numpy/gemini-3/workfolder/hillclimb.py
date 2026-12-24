import json
import random
import time
from sim import generate_siege, validate_fort, COST
from fastsim import FastEvaluator
from optimize import (
    ORBITS, ORBIT_CELLS, N_ORBITS, ORBIT_IDX,
    state_to_blocks_dict, build_ordered_blocks, seed_canopy_v1
)


def seed_canopy_v2():
    st = seed_canopy_v1()
    # Stronger subfloor next to core (j==1 at z=1 -> stone)
    st[ORBIT_IDX[(0, 1, 1)]] = 2
    st[ORBIT_IDX[(1, 1, 1)]] = 2
    # Add cardinal ram stoppers at j=8, 9 so rams never break j=3 pillar!
    for j in (8, 9):
        st[ORBIT_IDX[(0, j, 0)]] = 2
        st[ORBIT_IDX[(1, j, 0)]] = 1
    return st


def seed_canopy_v3():
    # Deeper canopy z=1..4 over core neighborhood + cheaper checker outer walls + deep ram belt
    st = [0] * N_ORBITS
    for z in range(2, 6):
        st[ORBIT_IDX[(0, 0, z)]] = 2
    for i in range(4):
        for z in range(3):
            st[ORBIT_IDX[(i, 3, z)]] = 2
    for i in range(3):
        for j in range(i, 3):
            if i == 0 and j == 0:
                continue
            st[ORBIT_IDX[(i, j, 1)]] = 2 if j == 1 else 1
            st[ORBIT_IDX[(i, j, 2)]] = 2
            if j <= 2 and i <= 1:
                st[ORBIT_IDX[(i, j, 3)]] = 4  # checker wood/stone roof!
    for j in range(4, 10):
        for i in range(j + 1):
            if i <= 1:
                st[ORBIT_IDX[(i, j, 0)]] = 2 if j <= 8 else 1
            elif j <= 7:
                st[ORBIT_IDX[(i, j, 0)]] = 1
    return st


if __name__ == "__main__":
    t0 = time.time()
    train_sieges = [generate_siege(11000 + i) for i in range(120)]
    val_sieges = [generate_siege(15000 + i) for i in range(250)]
    fe_tr = FastEvaluator(train_sieges)
    fe_val = FastEvaluator(val_sieges)

    candidates = [("v1", seed_canopy_v1()), ("v2", seed_canopy_v2()), ("v3", seed_canopy_v3())]
    best_st = None
    best_tr = -1.0
    for name, st in candidates:
        ob, cost = build_ordered_blocks(state_to_blocks_dict(st))
        if ob is None:
            print(f"Seed {name} invalid cost={cost}")
            continue
        tr = fe_tr.eval_blocks(ob)
        va = fe_val.eval_blocks(ob)
        print(f"Seed {name}: tr={tr:.3f} val={va:.3f} cost={cost} rep={1000-cost}")
        if tr > best_tr:
            best_tr = tr
            best_st = list(st)

    # Relevant orbits for exhaustive coordinate ascent
    active_orbits = [
        idx for idx, (i, j, z) in enumerate(ORBITS)
        if (z == 0 and 3 <= j <= 10) or (1 <= z <= 6 and j <= 4)
    ]
    print(f"Active orbits count: {len(active_orbits)}")

    rng = random.Random(123)
    best_val_saved = -1.0

    for pass_num in range(1, 8):
        if time.time() - t0 > 32.0:
            break
        improved = 0
        order = list(active_orbits)
        rng.shuffle(order)
        for idx in order:
            if time.time() - t0 > 32.0:
                break
            i, j, z = ORBITS[idx]
            cur_val = best_st[idx]
            states = [0, 1, 2, 4, 5] if z == 0 else ([0, 1, 2, 3, 4] if j <= 1 and z <= 2 else [0, 1, 2, 4])
            for cand_s in states:
                if cand_s == cur_val:
                    continue
                best_st[idx] = cand_s
                ob, cost = build_ordered_blocks(state_to_blocks_dict(best_st))
                if ob is not None:
                    sc = fe_tr.eval_blocks(ob)
                    if sc > best_tr + 1e-9:
                        best_tr = sc
                        cur_val = cand_s
                        improved += 1
                best_st[idx] = cur_val

        # Also try 150 random budget-reallocation swaps (downgrade one non-zero orbit, upgrade another!)
        nonzero = [idx for idx in active_orbits if best_st[idx] != 0]
        for _ in range(150):
            if time.time() - t0 > 32.0 or not nonzero:
                break
            idx_down = rng.choice(nonzero)
            idx_up = rng.choice(active_orbits)
            if idx_down == idx_up:
                continue
            old_d, old_u = best_st[idx_down], best_st[idx_up]
            for nd in ([0, 1, 5] if ORBITS[idx_down][2] == 0 else [0, 1, 4]):
                if nd == old_d:
                    continue
                for nu in ([1, 2, 4] if ORBITS[idx_up][2] == 0 else [1, 2, 3, 4]):
                    if nu == old_u:
                        continue
                    best_st[idx_down] = nd
                    best_st[idx_up] = nu
                    ob, cost = build_ordered_blocks(state_to_blocks_dict(best_st))
                    if ob is not None:
                        sc = fe_tr.eval_blocks(ob)
                        if sc > best_tr + 1e-9:
                            best_tr = sc
                            old_d, old_u = nd, nu
                            improved += 1
                            nonzero = [ix for ix in active_orbits if best_st[ix] != 0]
                    best_st[idx_down] = old_d
                    best_st[idx_up] = old_u

        ob, cost = build_ordered_blocks(state_to_blocks_dict(best_st))
        va = fe_val.eval_blocks(ob)
        print(f"Pass {pass_num} ({time.time()-t0:.1f}s): improved={improved} | tr={best_tr:.3f} | val250={va:.3f} | cost={cost} rep={1000-cost}")
        if va > best_val_saved:
            best_val_saved = va
            fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for x, y, z, t in ob]}
            ok, msg = validate_fort(fort)
            assert ok, msg
            with open("best_hc.json", "w") as f:
                json.dump(fort, f)
        if improved == 0:
            break
