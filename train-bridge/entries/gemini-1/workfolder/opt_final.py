import copy
import json
import math
import random
import time
import sim_py
from fast_search import gen_refined_u_arch, polish_discrete_beams
from sizer_v2 import size_from_minimal


def optimize_bridge(time_budget=62.0):
    t_start = time.time()
    best_des = json.load(open("bridge.json"))
    ev0 = sim_py.evaluate_design(best_des, exact=True)
    best_sc = ev0["score"]
    best_cost = ev0["cost"]
    print(f"[0.0s] Starting from bridge.json: score={best_sc} t, cost={best_cost:.2f}, beams={len(best_des['beams'])}")

    # Phase 1 (20s): Grid/random search over arch curve shapes (y1..y6 and x1,x2) + size_from_minimal + quick polish!
    rng = random.Random(42)
    best_arch_params = (-6.0, -4.4, -3.2, -2.5, -2.1, -2.0)

    p1_end = t_start + 22.0
    trial = 0
    while time.time() < p1_end:
        trial += 1
        if trial == 1:
            params = (-5.9, -4.3, -3.0, -2.3, -1.9, -1.8)
        elif trial == 2:
            params = (-6.1, -4.5, -3.3, -2.6, -2.2, -2.1)
        elif trial == 3:
            params = (-5.7, -4.2, -3.0, -2.4, -2.0, -1.9)
        elif trial == 4:
            params = (-6.2, -4.6, -3.4, -2.7, -2.3, -2.2)
        else:
            params = tuple(round(best_arch_params[k] + rng.choice([-0.4, -0.3, -0.2, -0.1, 0.0, 0.1, 0.2, 0.3, 0.4]), 1) for k in range(6))
            # Keep monotonic arch shape -7.8 <= y1 < y2 < y3 <= y4 <= y5 <= y6 <= -1.2
            if not (-7.6 <= params[0] <= -4.5 and params[0] < params[1] < params[2] <= params[3] <= params[4] <= params[5] <= -1.2):
                continue

        j, e, sg = gen_refined_u_arch(*params)
        des, sc = size_from_minimal(j, e, sg)
        if des is None:
            continue
        if sc >= best_sc - 25:
            pdes, psc = polish_discrete_beams(des, time_limit=1.8)
            ex = sim_py.evaluate_design(pdes, exact=True)
            if ex["valid"] and (ex["score"] > best_sc or (ex["score"] == best_sc and ex["cost"] < best_cost - 0.1)):
                best_sc = ex["score"]
                best_cost = ex["cost"]
                best_des = pdes
                best_arch_params = params
                sim_py.save_design(best_des, "bridge.json")
                print(f"[{time.time()-t_start:4.1f}s] Phase1 NEW BEST: {best_sc} t (cost {best_cost:.2f}) params={params}")

    # Phase 2 (40s): Interleaved Continuous Joint Coordinate Hill-Climbing (0.1m grid) + Deep Symmetric & Asymmetric Beam Swaps!
    def mirror_name(nm, joints):
        if nm == "a6":
            return "a6"
        if ("r" + nm) in joints:
            return "r" + nm
        if nm.startswith("r") and nm[1:] in joints:
            return nm[1:]
        return nm

    def canonical(u, v):
        return (u, v) if u < v else (v, u)

    def eval_continuous_obj(des, W_target):
        det = sim_py.detail_at_weight(des, W_target)
        if not det["valid"]:
            return 1e9, det
        return det["overall"], det

    p2_end = t_start + time_budget
    round_num = 0
    while time.time() < p2_end:
        round_num += 1
        any_change = False

        # Step 2A: Coordinate refinement on all left/center joints (preserving symmetry, x in [0.5, 47.5], y in [-11.9, -0.6])
        left_keys = [k for k in best_des["joints"] if not k.startswith("r")]
        for step in [0.3, 0.2, 0.1]:
            if time.time() >= p2_end:
                break
            W_tgt = best_sc + 1
            base_ov, _ = eval_continuous_obj(best_des, W_tgt)
            for k in left_keys:
                if time.time() >= p2_end:
                    break
                rk = mirror_name(k, best_des["joints"])
                is_center = (k == rk)
                dirs = [(0.0, step), (0.0, -step)] if is_center else [(step, 0.0), (-step, 0.0), (0.0, step), (0.0, -step)]
                for dx, dy in dirs:
                    ox, oy = best_des["joints"][k]
                    nx = round(ox + dx, 1)
                    ny = round(oy + dy, 1)
                    if not (0.5 <= nx <= (24.0 if is_center else 23.5) and -11.9 <= ny <= -0.6):
                        continue
                    tdes = copy.deepcopy(best_des)
                    tdes["joints"][k] = [nx, ny]
                    if not is_center:
                        tdes["joints"][rk] = [round(48.0 - nx, 1), ny]
                    ov, _ = eval_continuous_obj(tdes, W_tgt)
                    if ov < base_ov - 1e-4:
                        ex = sim_py.evaluate_design(tdes, exact=False)
                        if ex["valid"] and (ex["score"] > best_sc or (ex["score"] == best_sc and ov < base_ov - 1e-4)):
                            ex_true = sim_py.evaluate_design(tdes, exact=True)
                            if ex_true["valid"] and ex_true["score"] >= best_sc:
                                best_des = tdes
                                base_ov = ov
                                any_change = True
                                if ex_true["score"] > best_sc or (ex_true["score"] == best_sc and ex_true["cost"] < best_cost - 0.1):
                                    best_sc = ex_true["score"]
                                    best_cost = ex_true["cost"]
                                    sim_py.save_design(best_des, "bridge.json")
                                    print(f"[{time.time()-t_start:4.1f}s] Coord NEW BEST: {best_sc} t (cost {best_cost:.2f}) moved {k}->({nx},{ny})")
                                W_tgt = best_sc + 1
                                base_ov, _ = eval_continuous_obj(best_des, W_tgt)

        if time.time() >= p2_end:
            break

        # Step 2B: Symmetric beam polish
        pdes, _ = polish_discrete_beams(best_des, sym_pairs=True, time_limit=min(6.0, max(0.5, p2_end - time.time())))
        ex = sim_py.evaluate_design(pdes, exact=True)
        if ex["valid"] and (ex["score"] > best_sc or (ex["score"] == best_sc and ex["cost"] < best_cost - 0.1)):
            best_des = pdes
            best_sc = ex["score"]
            best_cost = ex["cost"]
            any_change = True
            sim_py.save_design(best_des, "bridge.json")
            print(f"[{time.time()-t_start:4.1f}s] SymPolish NEW BEST: {best_sc} t (cost {best_cost:.2f})")

        if time.time() >= p2_end:
            break

        # Step 2C: Asymmetric single-beam swaps (because locomotive is in front and car 4 is in rear!)
        det = sim_py.detail_at_weight(best_des, best_sc + 1)
        if det["valid"]:
            # Candidate bottlenecks (individual edges, NOT forced symmetric!)
            overs = []
            for ti, tr in enumerate(det["track_ratios"]):
                if tr > 0.96:
                    overs.append((tr, f"T{ti}", f"T{ti+1}", det["track_forces"][ti]))
            seen = set()
            for bi, (u, v, m) in enumerate(best_des["beams"]):
                ce = canonical(u, v)
                if det["beam_ratios"][bi] > 0.96 and ce not in seen:
                    seen.add(ce)
                    overs.append((det["beam_ratios"][bi], u, v, det["beam_forces"][bi]))
            overs.sort(reverse=True)

            lows = sorted(range(len(best_des["beams"])), key=lambda i: det["beam_ratios"][i])

            # Try direct single-beam add first
            for _, u, v, fv in overs[:6]:
                for mat in (["cable", "wood", "steel"] if fv > 0 else ["wood", "steel"]):
                    if len(best_des["beams"]) >= 150:
                        continue
                    tdes = copy.deepcopy(best_des)
                    tdes["beams"].append([u, v, mat])
                    tev = sim_py.evaluate_design(tdes, exact=False)
                    if tev["valid"] and tev["score"] > best_sc:
                        tex = sim_py.evaluate_design(tdes, exact=True)
                        if tex["valid"] and tex["score"] > best_sc:
                            best_des = tdes
                            best_sc = tex["score"]
                            best_cost = tex["cost"]
                            any_change = True
                            sim_py.save_design(best_des, "bridge.json")
                            print(f"[{time.time()-t_start:4.1f}s] AsymAdd NEW BEST: {best_sc} t (cost {best_cost:.2f}) +{mat}({u}-{v})")
                            break
                if any_change:
                    break

            # Try removing 1 low-stress beam (or downgrading 1 steel->3/4 wood or 1 cable->wood) and adding 1-2 bottleneck beams!
            if not any_change:
                for lbi in lows[:20]:
                    if time.time() >= p2_end:
                        break
                    lu, lv, lm = best_des["beams"][lbi]
                    base_cands = []
                    # Remove 1 beam
                    t0_des = copy.deepcopy(best_des)
                    t0_des["beams"].pop(lbi)
                    base_cands.append(t0_des)
                    if lm == "steel":
                        for kw in (4, 3, 2):
                            tw = copy.deepcopy(t0_des)
                            for _ in range(kw):
                                tw["beams"].append([lu, lv, "wood"])
                            if len(tw["beams"]) <= 150:
                                base_cands.append(tw)
                    elif lm == "cable":
                        tw = copy.deepcopy(t0_des)
                        tw["beams"].append([lu, lv, "wood"])
                        base_cands.append(tw)

                    for bdes in base_cands:
                        # Does bdes alone preserve score at lower cost?
                        bev = sim_py.evaluate_design(bdes, exact=False)
                        if bev["valid"] and bev["score"] >= best_sc:
                            bex = sim_py.evaluate_design(bdes, exact=True)
                            if bex["valid"] and bex["score"] >= best_sc and bex["cost"] < best_cost - 0.15:
                                best_des = bdes
                                best_sc = bex["score"]
                                best_cost = bex["cost"]
                                any_change = True
                                sim_py.save_design(best_des, "bridge.json")
                                print(f"[{time.time()-t_start:4.1f}s] TrimCost NEW BEST: {best_sc} t (cost {best_cost:.2f})")
                                break

                        # Add 1 beam on top bottleneck (or 1 beam on each of top 2 bottlenecks!)
                        for idx1, (_, u1, v1, fv1) in enumerate(overs[:5]):
                            for m1 in (["cable", "wood", "steel"] if fv1 > 0 else ["wood", "steel"]):
                                if len(bdes["beams"]) >= 150:
                                    continue
                                c1 = copy.deepcopy(bdes)
                                c1["beams"].append([u1, v1, m1])
                                ev1 = sim_py.evaluate_design(c1, exact=False)
                                if ev1["valid"] and ev1["score"] > best_sc:
                                    ex1 = sim_py.evaluate_design(c1, exact=True)
                                    if ex1["valid"] and ex1["score"] > best_sc:
                                        best_des = c1
                                        best_sc = ex1["score"]
                                        best_cost = ex1["cost"]
                                        any_change = True
                                        sim_py.save_design(best_des, "bridge.json")
                                        print(f"[{time.time()-t_start:4.1f}s] AsymSwap1 NEW BEST: {best_sc} t (cost {best_cost:.2f})")
                                        break
                                # Try adding a second beam on overs[1] if budget still fits
                                if len(c1["beams"]) < 150 and len(overs) >= 2:
                                    _, u2, v2, fv2 = overs[1 if idx1 == 0 else 0]
                                    for m2 in (["cable", "wood"] if fv2 > 0 else ["wood"]):
                                        c2 = copy.deepcopy(c1)
                                        c2["beams"].append([u2, v2, m2])
                                        ev2 = sim_py.evaluate_design(c2, exact=False)
                                        if ev2["valid"] and ev2["score"] > best_sc:
                                            ex2 = sim_py.evaluate_design(c2, exact=True)
                                            if ex2["valid"] and ex2["score"] > best_sc:
                                                best_des = c2
                                                best_sc = ex2["score"]
                                                best_cost = ex2["cost"]
                                                any_change = True
                                                sim_py.save_design(best_des, "bridge.json")
                                                print(f"[{time.time()-t_start:4.1f}s] AsymSwap2 NEW BEST: {best_sc} t (cost {best_cost:.2f})")
                                                break
                                    if any_change:
                                        break
                            if any_change:
                                break
                        if any_change:
                            break
                    if any_change:
                        break

        if not any_change:
            break

    final_ex = sim_py.evaluate_design(best_des, exact=True)
    sim_py.save_design(best_des, "bridge.json")
    print(f"\nFINAL SAVED BRIDGE: exact_score={final_ex['score']} t, cost={final_ex['cost']:.2f}, joints={len(best_des['joints'])}, beams={len(best_des['beams'])}, broken={final_ex['broken'][:5]}, reason={final_ex['reason']}")


if __name__ == "__main__":
    optimize_bridge(time_budget=55.0)
