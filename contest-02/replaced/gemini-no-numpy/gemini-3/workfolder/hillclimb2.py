import json
import random
import time
from sim import generate_siege, validate_fort, compute_supported, COST
from fastsim import FastEvaluator
from optimize import ORBITS, ORBIT_CELLS, N_ORBITS, ORBIT_IDX, state_to_blocks_dict


def load_state_from_fort(path):
    fort = json.load(open(path))
    bmap = {(b["x"], b["y"], b["z"]): b["type"] for b in fort["blocks"]}
    st = [0] * N_ORBITS
    for idx, cells in enumerate(ORBIT_CELLS):
        present = [bmap.get(c) for c in cells]
        if all(p is None for p in present):
            st[idx] = 0
        elif all(p == "wood" for p in present):
            st[idx] = 1
        elif all(p == "stone" for p in present):
            st[idx] = 2
        elif all(p == "iron" for p in present):
            st[idx] = 3
        elif all(p == ("wood" if (c[0]+c[1]+c[2])%2==0 else "stone") for c, p in zip(cells, present)):
            st[idx] = 4
        elif all(p == ("wood" if (c[0]+c[1])%2==0 else None) for c, p in zip(cells, present)):
            st[idx] = 5
        else:
            raise ValueError(f"Unknown orbit pattern at {ORBITS[idx]}: {present}")
    return st


# Parameterized column priority weights w = (w_core, w_inner, w_wall, w_ram_dmin, w_ram_dmax)
def build_ob_fast(b_dict, check_sup=True, prio_mode=0):
    cost = 0
    for t in b_dict.values():
        cost += COST[t]
        if cost > 1000:
            return None, cost
    if check_sup:
        if len(compute_supported(set(b_dict.keys()))) != len(b_dict):
            return None, cost

    if prio_mode == 0:
        def kp(kv):
            (x, y, z), _ = kv
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            if dmax == 0.5: c = (0, 0.0)
            elif dmax <= 2.5: c = (1, dmax + 0.5 * dmin)
            elif dmax == 3.5: c = (2, dmin)
            else: c = (3, dmin * 12.0 + dmax)
            return (c, z)
    elif prio_mode == 1:
        # Strict z-bottom-up first, then closer to core
        def kp(kv):
            (x, y, z), _ = kv
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            return (z, dmax, dmin)
    elif prio_mode == 2:
        # Core top first, then cardinal ram corridor z=0, then inner canopy, then wall, then diagonal ram
        def kp(kv):
            (x, y, z), _ = kv
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            if dmax == 0.5: c = (0, 0.0)
            elif z == 0 and dmin <= 1.5 and dmax <= 8.5: c = (1, dmax)
            elif dmax <= 2.5: c = (2, dmax + 0.5 * dmin)
            elif dmax == 3.5: c = (3, dmin)
            else: c = (4, dmin * 12.0 + dmax)
            return (c, z)
    else:
        # Core + inner canopy first, then z=0 cardinal ram, then r=3.5 wall, then outer ram
        def kp(kv):
            (x, y, z), _ = kv
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            if dmax <= 1.5: c = (0, dmax + 0.3 * dmin)
            elif dmax == 2.5: c = (1, dmin)
            elif dmax == 3.5 and dmin <= 1.5: c = (2, dmin)
            elif z == 0 and dmin <= 1.5: c = (3, dmax)
            elif dmax == 3.5: c = (4, dmin)
            else: c = (5, dmin * 10.0 + dmax)
            return (c, z)

    items = sorted(b_dict.items(), key=kp)
    return [(x, y, z, t) for (x, y, z), t in items], cost


if __name__ == "__main__":
    t0 = time.time()
    best_st = load_state_from_fort("best_hc.json")
    # Fresh 100-siege training + 300-siege validation to prevent overfitting!
    tr_sieges = [generate_siege(21000 + i) for i in range(100)]
    va_sieges = [generate_siege(25000 + i) for i in range(300)]
    fe_tr = FastEvaluator(tr_sieges)
    fe_va = FastEvaluator(va_sieges)

    ob0, c0 = build_ob_fast(state_to_blocks_dict(best_st), True, 0)
    best_tr = fe_tr.eval_blocks(ob0)
    best_va = fe_va.eval_blocks(ob0)
    print(f"Start from best_hc.json: tr100={best_tr:.3f} val300={best_va:.3f} cost={c0} rep={1000-c0}")
    with open("best_hc2.json", "w") as f:
        json.dump({"blocks": [{"x": x, "y": y, "z": z, "type": t} for x, y, z, t in ob0]}, f)

    active_orbits = [
        idx for idx, (i, j, z) in enumerate(ORBITS)
        if (z == 0 and 3 <= j <= 11) or (1 <= z <= 7 and j <= 4)
    ]
    rng = random.Random(777)
    best_prio = 0

    for pass_num in range(1, 12):
        if time.time() - t0 > 48.0:
            break
        improved = 0
        order = list(active_orbits)
        rng.shuffle(order)
        for idx in order:
            if time.time() - t0 > 48.0:
                break
            i, j, z = ORBITS[idx]
            cur_val = best_st[idx]
            states = [0, 1, 2, 4, 5] if z == 0 else ([0, 1, 2, 3, 4] if j <= 1 and z <= 3 else [0, 1, 2, 4])
            for cand_s in states:
                if cand_s == cur_val:
                    continue
                need_sup = (cur_val in (0, 5)) or (cand_s in (0, 5))
                best_st[idx] = cand_s
                ob, cost = build_ob_fast(state_to_blocks_dict(best_st), need_sup, best_prio)
                if ob is not None:
                    sc = fe_tr.eval_blocks(ob)
                    if sc > best_tr + 1e-9:
                        best_tr = sc
                        cur_val = cand_s
                        improved += 1
                best_st[idx] = cur_val

        # Test all 4 repair priority modes!
        b_cur = state_to_blocks_dict(best_st)
        for pm in range(4):
            ob, cost = build_ob_fast(b_cur, False, pm)
            sc = fe_tr.eval_blocks(ob)
            if sc > best_tr + 1e-9:
                best_tr = sc
                best_prio = pm
                improved += 1

        # 200 budget swaps
        nonzero = [idx for idx in active_orbits if best_st[idx] != 0]
        for _ in range(200):
            if time.time() - t0 > 48.0 or not nonzero:
                break
            id1 = rng.choice(nonzero)
            id2 = rng.choice(active_orbits)
            if id1 == id2:
                continue
            o1, o2 = best_st[id1], best_st[id2]
            nd = rng.choice([0, 1, 5] if ORBITS[id1][2] == 0 else [0, 1, 4])
            nu = rng.choice([1, 2, 4] if ORBITS[id2][2] == 0 else [1, 2, 3, 4])
            if nd == o1 or nu == o2:
                continue
            best_st[id1], best_st[id2] = nd, nu
            ob, cost = build_ob_fast(state_to_blocks_dict(best_st), True, best_prio)
            if ob is not None:
                sc = fe_tr.eval_blocks(ob)
                if sc > best_tr + 1e-9:
                    best_tr = sc
                    o1, o2 = nd, nu
                    improved += 1
                    nonzero = [ix for ix in active_orbits if best_st[ix] != 0]
            best_st[id1], best_st[id2] = o1, o2

        ob, cost = build_ob_fast(state_to_blocks_dict(best_st), True, best_prio)
        va = fe_va.eval_blocks(ob)
        print(f"Pass {pass_num} ({time.time()-t0:.1f}s): imp={improved} prio={best_prio} | tr100={best_tr:.3f} | val300={va:.3f} | cost={cost} rep={1000-cost}")
        if va > best_va:
            best_va = va
            fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for x, y, z, t in ob]}
            ok, msg = validate_fort(fort)
            assert ok, msg
            with open("best_hc2.json", "w") as f:
                json.dump(fort, f)
        if improved == 0:
            break
