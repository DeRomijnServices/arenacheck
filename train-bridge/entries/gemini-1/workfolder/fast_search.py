import copy
import math
import random
import time
import sim_py
from test_archetypes import build_sym_system
from sizer_v2 import size_from_minimal
from explore import edge_len


def gen_forth_cantilever_arch(y_top=11.0, y_mid=-3.0):
    # Forth-bridge hybrid:
    # Overhead cable stays from short tower (0, y_top) backstayed to LB(-12, 0) supporting T3, T4 +
    # Sub-deck parabolic arch from L2(0, -8) to (24, y_mid) supporting T1..T11!
    h = y_mid + 8.0
    def ya(x):
        return round(-8.0 + h * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    left_j = {
        "a1": (4.0, ya(4.0)),
        "a2": (8.0, ya(8.0)),
        "a3": (12.0, ya(12.0)),
        "a4": (16.0, ya(16.0)),
        "a5": (20.0, ya(20.0)),
        # Short braced mast at x=0 (height y_top <= 10 -> 2 segments <= 5m!)
        "p1": (0.0, round(0.5 * y_top, 1)),
        "p2": (0.0, round(y_top, 1)),
        "pb": (-3.5, round(0.5 * y_top, 1)),
    }
    center_j = {"a6": (24.0, round(y_mid, 1))}
    sym_e = [
        # Sub-deck arch
        ("L2", "a1", "comp", False),
        ("a1", "a2", "comp", False),
        ("a2", "a3", "comp", False),
        ("a3", "a4", "comp", False),
        ("a4", "a5", "comp", False),
        ("a5", "a6", "comp", False),
        ("L1", "a1", "comp", False),
        ("a1", "T1", "comp", False),
        ("a2", "T2", "comp", False),
        ("a3", "T3", "comp", False),
        ("a4", "T4", "comp", False),
        ("a5", "T5", "comp", False),
        # Sub-deck web
        ("T0", "a1", "any", False),
        ("T1", "a2", "any", False),
        ("a1", "T2", "any", True),
        ("T2", "a3", "any", False),
        ("a2", "T3", "any", True),
        ("T3", "a4", "any", False),
        ("a3", "T4", "any", True),
        ("T4", "a5", "any", False),
        ("a4", "T5", "any", True),
        ("T5", "a6", "any", False),
        ("a5", "T6", "any", True),
        # Overhead mast + backstay + forestays relieving T1-T2 tension & midspan!
        ("T0", "p1", "comp", False),
        ("p1", "p2", "comp", False),
        ("T0", "pb", "comp", False),
        ("pb", "p1", "comp", False),
        ("pb", "p2", "comp", False),
        ("LB", "pb", "cable", True),
        ("LB", "p2", "cable", False),
        ("p2", "T2", "cable", True),
        ("p2", "T3", "cable", False),
        ("p2", "T4", "cable", False),
        ("p2", "T5", "cable", True),
    ]
    for i in range(6):
        sym_e.append((f"T{i}", f"T{i+1}", "track", True))
    center_e = [("a6", "T6", "comp", False)]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def gen_refined_u_arch(y1=-6.0, y2=-4.4, y3=-3.2, y4=-2.5, y5=-2.1, y6=-2.0):
    # Sub-deck arch with split steep diagonals so NO member exceeds 5.3m!
    left_j = {
        "a1": (4.0, y1),
        "a2": (8.0, y2),
        "a3": (12.0, y3),
        "a4": (16.0, y4),
        "a5": (20.0, y5),
        # Intermediate joint splitting a1(4,-6) -> T2(8,0) if needed, or m1 at (4, -3.0)!
        "m1": (4.0, round(0.5 * y1, 1)),
        "m2": (8.0, round(0.5 * y2, 1)),
    }
    center_j = {"a6": (24.0, y6)}
    sym_e = [
        ("L2", "a1", "comp", False),
        ("a1", "a2", "comp", False),
        ("a2", "a3", "comp", False),
        ("a3", "a4", "comp", False),
        ("a4", "a5", "comp", False),
        ("a5", "a6", "comp", False),
        ("L1", "a1", "comp", False),
        ("L1", "m1", "comp", True),
        # Verticals (split at x=4, 8 so L <= 3.2m!)
        ("a1", "m1", "comp", False),
        ("m1", "T1", "comp", False),
        ("a2", "m2", "comp", False),
        ("m2", "T2", "comp", False),
        ("a3", "T3", "comp", False),
        ("a4", "T4", "comp", False),
        ("a5", "T5", "comp", False),
        # Short non-buckling diagonals!
        ("T0", "m1", "any", False),
        ("m1", "a2", "any", True),
        ("m1", "m2", "comp", False),
        ("m1", "T2", "comp", False), # L = hypot(4, 3.0) = 5.0m instead of 7.38m!!
        ("T1", "m2", "any", False),
        ("m2", "a3", "any", True),
        ("m2", "T3", "comp", False), # L = hypot(4, 2.2) = 4.57m!!
        ("T2", "a3", "any", False),
        ("a3", "T4", "comp", False),
        ("T3", "a4", "any", False),
        ("a4", "T5", "comp", False),
        ("T4", "a5", "any", False),
        ("a5", "T6", "comp", False),
        ("T5", "a6", "any", False),
        # Optional sub-cable tie from T0 to bottom of arch!
        ("T0", "a2", "cable", True),
        ("T0", "a3", "cable", True),
        ("T0", "a4", "cable", True),
        ("T0", "a5", "cable", True),
        ("T0", "a6", "cable", True),
    ]
    for i in range(6):
        sym_e.append((f"T{i}", f"T{i+1}", "track", True))
    center_e = [("a6", "T6", "comp", False)]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def gen_pratt_underslung(yc2=-5.0, yc3=-7.8, yc4=-9.8, yc5=-11.0, yc6=-11.4):
    # Pure Pratt underslung cable truss WITHOUT continuous mid-tier arch short-circuit!
    # Each vertical column (x=12, 16, 20, 24) is laterally braced ONLY by a triangle to the neighbor post or X-cables!
    left_j = {
        "k1": (3.4, -4.6),
        "c2": (8.0, yc2),
        "m3": (12.0, round(0.5 * yc3, 1)),
        "c3": (12.0, yc3),
        "m4": (16.0, round(0.5 * yc4, 1)),
        "c4": (16.0, yc4),
        "m5": (20.0, round(0.35 * yc5, 1)),
        "n5": (20.0, round(0.68 * yc5, 1)),
        "c5": (20.0, yc5),
    }
    center_j = {
        "m6": (24.0, round(0.35 * yc6, 1)),
        "n6": (24.0, round(0.68 * yc6, 1)),
        "c6": (24.0, yc6),
    }
    sym_e = [
        # Independent rock knee ONLY for T1! (Not connected to c2!)
        ("L2", "k1", "comp", False),
        ("L1", "k1", "comp", False),
        ("k1", "T1", "comp", False),
        ("T0", "k1", "cable", True),
        # Verticals (all segments <= 4.9m!)
        ("T2", "c2", "comp", False),
        ("T3", "m3", "comp", False),
        ("m3", "c3", "comp", False),
        ("T4", "m4", "comp", False),
        ("m4", "c4", "comp", False),
        ("T5", "m5", "comp", False),
        ("m5", "n5", "comp", False),
        ("n5", "c5", "comp", False),
        # Local lateral column stabilization (no rock connection to L2!)
        ("c2", "m3", "comp", False),
        ("m3", "m4", "comp", False),
        ("m4", "m5", "comp", False),
        ("m5", "m6", "comp", False),
        ("c4", "n5", "comp", False),
        ("n5", "n6", "comp", False),
        # Web stiffening X-cables/struts
        ("T1", "c2", "cable", False),
        ("c2", "T3", "any", False),
        ("T2", "m3", "any", True),
        ("T2", "c3", "cable", False),
        ("c3", "T4", "any", True),
        ("m3", "T4", "any", False),
        ("T3", "c4", "cable", False),
        ("m4", "T5", "any", False),
        ("T4", "c5", "cable", True),
        ("m5", "T6", "any", False),
        ("T5", "m6", "any", False),
        # Main parabolic tension cable from T0!
        ("T0", "c2", "cable", False),
        ("c2", "c3", "cable", False),
        ("c3", "c4", "cable", False),
        ("c4", "c5", "cable", False),
        ("c5", "c6", "cable", False),
        # Direct fan cables from T0
        ("T0", "c3", "cable", True),
        ("T0", "c4", "cable", True),
        ("T0", "c5", "cable", True),
        ("T0", "c6", "cable", True),
    ]
    for i in range(6):
        sym_e.append((f"T{i}", f"T{i+1}", "track", True))
    center_e = [
        ("T6", "m6", "comp", False),
        ("m6", "n6", "comp", False),
        ("n6", "c6", "comp", False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def polish_discrete_beams(design, sym_pairs=True, time_limit=15.0):
    """
    Direct exact-score discrete beam hill-climber & swapper!
    Tries adding beams with remaining budget, upgrading wood->cable / wood->steel,
    or swapping 1 under-stressed beam for 1 bottleneck beam!
    """
    t0 = time.time()
    best_des = copy.deepcopy(design)
    ev = sim_py.evaluate_design(best_des, exact=False)
    best_sc = ev["score"]
    best_cost = ev["cost"]

    joints = best_des["joints"]

    # Build list of unique undirected edges currently present + track edges
    def canonical(u, v):
        return (u, v) if u < v else (v, u)

    def mirror_j(nm):
        if nm.startswith("T"):
            return f"T{12 - int(nm[1:])}"
        mp = {"L1": "R1", "R1": "L1", "L2": "R2", "R2": "L2", "LB": "RB", "RB": "LB"}
        if nm in mp: return mp[nm]
        if nm.startswith("r"):
            base = nm[1:]
            if base in joints: return base
        if ("r" + nm) in joints:
            return "r" + nm
        return nm

    while time.time() - t0 < time_limit:
        improved = False
        det = sim_py.detail_at_weight(best_des, best_sc + 1)
        if not det["valid"]:
            break

        # Find top overloaded user edges and track edges
        over_edges = []
        for ti, tr in enumerate(det["track_ratios"]):
            if tr > 0.96:
                over_edges.append((tr, f"T{ti}", f"T{ti+1}", det["track_forces"][ti]))
        seen_e = set()
        for bi, (u, v, m) in enumerate(best_des["beams"]):
            ce = canonical(u, v)
            r = det["beam_ratios"][bi]
            if r > 0.94 and ce not in seen_e:
                seen_e.add(ce)
                over_edges.append((r, u, v, det["beam_forces"][bi]))
        over_edges.sort(reverse=True)

        # Find lowest-ratio removable beams
        beam_Order = sorted(range(len(best_des["beams"])), key=lambda b: det["beam_ratios"][b])

        # 1. Try directly adding 1 (or symmetric pair) of wood/cable/steel on top bottleneck edges if budget allows!
        for _, u, v, fval in over_edges[:6]:
            mu, mv = mirror_j(u), mirror_j(v)
            is_self = (canonical(u, v) == canonical(mu, mv))
            cand_mats = ["cable", "wood", "steel"] if fval > 0 else ["wood", "steel"]
            for mat in cand_mats:
                tdes = copy.deepcopy(best_des)
                tdes["beams"].append([u, v, mat])
                if not is_self and sym_pairs:
                    tdes["beams"].append([mu, mv, mat])
                if len(tdes["beams"]) > 150:
                    continue
                tev = sim_py.evaluate_design(tdes, exact=False)
                if tev["valid"] and (tev["score"] > best_sc or (tev["score"] == best_sc and False)):
                    best_des = tdes
                    best_sc = tev["score"]
                    best_cost = tev["cost"]
                    improved = True
                    break
            if improved:
                break
        if improved:
            continue

        # 2. Try upgrading an existing beam on bottleneck edge (wood -> cable or wood -> steel or cable -> steel)
        for _, u, v, fval in over_edges[:6]:
            ce = canonical(u, v)
            mce = canonical(mirror_j(u), mirror_j(v))
            # Find matching beam indices
            idxs = [i for i, (bu, bv, bm) in enumerate(best_des["beams"]) if canonical(bu, bv) in (ce, mce)]
            if not idxs:
                continue
            cur_m = best_des["beams"][idxs[0]][2]
            for new_m in (["cable", "steel"] if cur_m == "wood" else (["steel"] if cur_m == "cable" else [])):
                tdes = copy.deepcopy(best_des)
                # Upgrade one beam (and its mirror if symmetric)
                b0 = next((i for i in idxs if canonical(tdes["beams"][i][0], tdes["beams"][i][1]) == ce and tdes["beams"][i][2] == cur_m), None)
                if b0 is None: continue
                tdes["beams"][b0][2] = new_m
                if ce != mce:
                    b1 = next((i for i in idxs if canonical(tdes["beams"][i][0], tdes["beams"][i][1]) == mce and tdes["beams"][i][2] == cur_m), None)
                    if b1 is not None:
                        tdes["beams"][b1][2] = new_m
                tev = sim_py.evaluate_design(tdes, exact=False)
                if tev["valid"] and tev["score"] > best_sc:
                    best_des = tdes
                    best_sc = tev["score"]
                    best_cost = tev["cost"]
                    improved = True
                    break
            if improved:
                break
        if improved:
            continue

        # 3. Try removing/downgrading 1 low-stress symmetric beam pair AND adding/upgrading 1 bottleneck pair!
        for low_bi in beam_Order[:16]:
            if time.time() - t0 >= time_limit:
                break
            lu, lv, lm = best_des["beams"][low_bi]
            lce = canonical(lu, lv)
            lmce = canonical(mirror_j(lu), mirror_j(lv))

            # Build reduced design (either downgrade steel->3wood / cable->wood or delete)
            variants = []
            # Delete pair
            tdel = copy.deepcopy(best_des)
            rem = [low_bi]
            if lce != lmce:
                m_bi = next((i for i, (bu, bv, bm) in enumerate(tdel["beams"]) if i != low_bi and canonical(bu, bv) == lmce and bm == lm), None)
                if m_bi is not None:
                    rem.append(m_bi)
            for idx in sorted(rem, reverse=True):
                tdel["beams"].pop(idx)
            variants.append(tdel)

            # Or downgrade steel -> 2 wood / 3 wood, cable -> wood
            if lm == "steel":
                for kw in (3, 2, 1):
                    tdw = copy.deepcopy(tdel)
                    for _ in range(kw):
                        tdw["beams"].append([lu, lv, "wood"])
                        if lce != lmce:
                            tdw["beams"].append([mirror_j(lu), mirror_j(lv), "wood"])
                    if len(tdw["beams"]) <= 150:
                        variants.append(tdw)
            elif lm == "cable":
                tdw = copy.deepcopy(tdel)
                tdw["beams"].append([lu, lv, "wood"])
                if lce != lmce:
                    tdw["beams"].append([mirror_j(lu), mirror_j(lv), "wood"])
                variants.append(tdw)

            for base_var in variants:
                # First check if base_var alone already keeps >= best_sc with lower cost!
                bev = sim_py.evaluate_design(base_var, exact=False)
                if bev["valid"] and bev["score"] >= best_sc and bev["cost"] < best_cost - 0.5:
                    best_des = base_var
                    best_sc = bev["score"]
                    best_cost = bev["cost"]
                    improved = True
                    break

                # Now try spending freed coins on top 4 bottleneck edges!
                for _, u, v, fval in over_edges[:4]:
                    mu, mv = mirror_j(u), mirror_j(v)
                    is_self = (canonical(u, v) == canonical(mu, mv))
                    for mat in (["cable", "wood", "steel"] if fval > 0 else ["wood", "steel"]):
                        cand = copy.deepcopy(base_var)
                        cand["beams"].append([u, v, mat])
                        if not is_self:
                            cand["beams"].append([mu, mv, mat])
                        if len(cand["beams"]) > 150:
                            continue
                        cev = sim_py.evaluate_design(cand, exact=False)
                        if cev["valid"] and cev["score"] > best_sc:
                            best_des = cand
                            best_sc = cev["score"]
                            best_cost = cev["cost"]
                            improved = True
                            break
                    if improved:
                        break
                if improved:
                    break
            if improved:
                break

        if not improved:
            break

    return best_des, best_sc


if __name__ == "__main__":
    cands = [
        ("Refined_U_arch_A", lambda: gen_refined_u_arch(-6.0, -4.4, -3.2, -2.5, -2.1, -2.0)),
        ("Refined_U_arch_B", lambda: gen_refined_u_arch(-5.8, -4.1, -2.9, -2.1, -1.7, -1.6)),
        ("Refined_U_arch_C", lambda: gen_refined_u_arch(-6.3, -4.8, -3.6, -2.9, -2.5, -2.4)),
        ("Forth_hybrid_9_-2.8", lambda: gen_forth_cantilever_arch(9.0, -2.8)),
        ("Forth_hybrid_8_-2.4", lambda: gen_forth_cantilever_arch(8.0, -2.4)),
        ("Pratt_underslung_A", lambda: gen_pratt_underslung(-5.0, -7.8, -9.6, -10.8, -11.2)),
        ("Pratt_underslung_B", lambda: gen_pratt_underslung(-4.6, -7.2, -9.0, -9.8, -10.0)),
    ]

    ranked = []
    for nm, fn in cands:
        j, e, sg = fn()
        des, sc = size_from_minimal(j, e, sg)
        if des is None:
            print(f"{nm:22s} | INVALID: {sc}")
            continue
        ev = sim_py.evaluate_design(des, exact=False)
        print(f"{nm:22s} | sized_score={ev['score']:4d} t | cost={ev['cost']:6.2f} | beams={len(des['beams']):3d}")
        ranked.append((ev["score"], nm, des))

    ranked.sort(reverse=True, key=lambda x: x[0])

    # Load current bridge.json to make sure we only overwrite if strictly better!
    import json
    cur_best_des = json.load(open("bridge.json"))
    cur_best_sc = sim_py.evaluate_design(cur_best_des, exact=True)["score"]
    print(f"Current bridge.json exact score: {cur_best_sc} t")

    # Polish top 3 designs + current bridge.json!
    to_polish = [(cur_best_sc, "current_best", cur_best_des)] + ranked[:3]
    for sc0, nm, des in to_polish:
        pdes, psc = polish_discrete_beams(des, time_limit=10.0)
        ex = sim_py.evaluate_design(pdes, exact=True)
        print(f"POLISHED {nm:20s} | exact_score={ex['score']:4d} t | cost={ex['cost']:6.2f} | beams={len(pdes['beams']):3d} | brk={ex['broken'][:4]}")
        if ex["score"] > cur_best_sc:
            cur_best_sc = ex["score"]
            cur_best_des = pdes
            sim_py.save_design(cur_best_des, "bridge.json")
            print(f"  >>> SAVED NEW RECORD TO bridge.json: {cur_best_sc} t (cost {ex['cost']:.2f})!")
