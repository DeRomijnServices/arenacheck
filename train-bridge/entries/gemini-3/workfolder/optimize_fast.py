import copy
import json
import math
import random
import time
from bridge_lib import FIXED_COORDS, eval_design, inspect_design, save_design
from explore import best_bundle_for_edge, fsd_size_skeleton


def build_parametric_underslung(n_haunch=2, sag=12.0, curve_exp=1.0, diag_style="x", two_tier_thresh=9.6):
    """
    n_haunch=2: T1, T2 on wall struts; B3..B9 (7 nodes) on underslung cable
    n_haunch=3: T1, T2, T3 on wall haunch arch; B4..B8 (5 nodes) on underslung cable
    diag_style: 'x' (both cable diagonals), 'pratt' (inward cable diagonals + middle X), 'warren' (no mid tiers where <=5m)
    """
    joints = {}
    edges = []

    if n_haunch == 2:
        # Place SL2 so BOTH L2->SL2 and SL2->T2 are as short as possible (midpoint is (4.0, -4.0), L=5.657m;
        # or split L2->T2 into 3 segments? Wait: 2 joints (2.7,-5.3) and (5.3,-2.7) -> L = 3.8m each -> FULL 40t wood!!)
        joints["SL1"] = (2.0, -4.0)
        joints["SL2a"] = (2.7, -5.3)
        joints["SL2b"] = (5.3, -2.7)
        joints["SR1"] = (46.0, -4.0)
        joints["SR2a"] = (45.3, -5.3)
        joints["SR2b"] = (42.7, -2.7)
        edges += [
            ("L2", "SL1", "rigid"), ("SL1", "T1", "rigid"), ("L1", "SL1", "rigid"),
            ("L2", "SL2a", "rigid"), ("SL2a", "SL2b", "rigid"), ("SL2b", "T2", "rigid"),
            ("SL1", "SL2a", "rigid"), ("T1", "SL2b", "rigid"),
            ("R2", "SR1", "rigid"), ("SR1", "T11", "rigid"), ("R1", "SR1", "rigid"),
            ("R2", "SR2a", "rigid"), ("SR2a", "SR2b", "rigid"), ("SR2b", "T10", "rigid"),
            ("SR1", "SR2a", "rigid"), ("T11", "SR2b", "rigid"),
        ]
        k_lo, k_hi = 3, 9
        m_base = {3: 42.0/60.0, 4: 52.0/60.0, 5: 58.0/60.0, 6: 1.0, 7: 58.0/60.0, 8: 52.0/60.0, 9: 42.0/60.0}
    else:
        joints["AL1"] = (4.0, -5.0)
        joints["AL2"] = (8.0, -2.5)
        joints["AR1"] = (44.0, -5.0)
        joints["AR2"] = (40.0, -2.5)
        edges += [
            ("L2", "AL1", "rigid"), ("AL1", "AL2", "rigid"), ("AL2", "T3", "rigid"),
            ("T1", "AL1", "rigid"), ("T2", "AL2", "rigid"), ("L1", "AL1", "opt"), ("AL1", "T2", "opt"),
            ("R2", "AR1", "rigid"), ("AR1", "AR2", "rigid"), ("AR2", "T9", "rigid"),
            ("T11", "AR1", "rigid"), ("T10", "AR2", "rigid"), ("R1", "AR1", "opt"), ("AR1", "T10", "opt"),
        ]
        k_lo, k_hi = 4, 8
        m_base = {4: 40.0/48.0, 5: 46.0/48.0, 6: 1.0, 7: 46.0/48.0, 8: 40.0/48.0}

    tiers = {}
    for k in range(k_lo, k_hi + 1):
        x = 4.0 * k
        yb = round(-sag * (m_base[k] ** curve_exp), 1)
        yb = max(-12.0, min(-3.0, yb))
        joints[f"B{k}"] = (x, yb)
        if abs(yb) > two_tier_thresh:
            joints[f"U{k}"] = (x, round(yb / 3.0, 1))
            joints[f"V{k}"] = (x, round(2.0 * yb / 3.0, 1))
            tiers[k] = 3
        elif abs(yb) > 4.9:
            joints[f"U{k}"] = (x, round(0.5 * yb, 1))
            tiers[k] = 2
        else:
            tiers[k] = 1

    # Main bottom cable
    edges.append(("T0", f"B{k_lo}", "cable_only"))
    for k in range(k_lo, k_hi):
        edges.append((f"B{k}", f"B{k+1}", "cable_only"))
    edges.append((f"B{k_hi}", "T12", "cable_only"))

    # Verticals
    for k in range(k_lo, k_hi + 1):
        if tiers[k] == 3:
            edges.append((f"T{k}", f"U{k}", "rigid"))
            edges.append((f"U{k}", f"V{k}", "rigid"))
            edges.append((f"V{k}", f"B{k}", "rigid"))
        elif tiers[k] == 2:
            edges.append((f"T{k}", f"U{k}", "rigid"))
            edges.append((f"U{k}", f"B{k}", "rigid"))
        else:
            edges.append((f"T{k}", f"B{k}", "rigid"))

    # Minimal local bracing of U and V nodes
    u_keys = [k for k in range(k_lo, k_hi + 1) if tiers[k] >= 2]
    for i in range(len(u_keys) - 1):
        edges.append((f"U{u_keys[i]}", f"U{u_keys[i+1]}", "rigid"))
    if len(u_keys) >= 2:
        edges.append((f"T{u_keys[0]}", f"U{u_keys[1]}", "rigid"))
        edges.append((f"T{u_keys[-1]}", f"U{u_keys[-2]}", "rigid"))

    v_keys = [k for k in range(k_lo, k_hi + 1) if tiers[k] == 3]
    for i in range(len(v_keys) - 1):
        edges.append((f"V{v_keys[i]}", f"V{v_keys[i+1]}", "rigid"))
    if len(v_keys) >= 2:
        edges.append((f"B{v_keys[0]}", f"V{v_keys[1]}", "rigid"))
        edges.append((f"B{v_keys[-1]}", f"V{v_keys[-2]}", "rigid"))
    elif len(v_keys) == 1:
        vk = v_keys[0]
        edges.append((f"B{vk-1}", f"V{vk}", "rigid"))
        edges.append((f"B{vk+1}", f"V{vk}", "rigid"))

    # Web diagonals
    for k in range(k_lo, k_hi):
        if diag_style == "x":
            edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
            edges.append((f"T{k+1}", f"B{k}", "cable_opt"))
        elif diag_style == "x_any":
            # Let FSD choose wood (1.0/m for <=40t!) OR cable (1.5/m for <=100t!)
            # Note: to prevent compression sizing on diagonals, we only size for tension? No, wood takes push!
            edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
            edges.append((f"T{k+1}", f"B{k}", "cable_opt"))
        elif diag_style == "pratt":
            if k < 6:
                edges.append((f"T{k}", f"B{k+1}", "any"))
            elif k > 6:
                edges.append((f"T{k+1}", f"B{k}", "any"))
            if k in (5, 6):
                edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
                edges.append((f"T{k+1}", f"B{k}", "cable_opt"))

    return joints, edges


def bottleneck_hillclimb(design, max_steps=400, time_limit=18.0):
    """
    Direct Discrete Beam + Symmetric Coordinate Hillclimber using exact C++ fast evaluator!
    1. Groups beams by unique edge (u, v) and also finds mirror edge (u', v').
    2. Repeatedly:
       - Identifies the FIRST broken beam (the exact bottleneck!) at collapse!
       - Tries upgrading the bottleneck edge (+mirror) (e.g. w->c, c->cc, ww->www, www->s, +w, +c),
         paying for it if cost > 800 by pruning/downgrading the LEAST utilized edges (ratio < 0.75)!
       - Interleaves symmetric 0.1m..0.5m coordinate moves on user joints!
    """
    t0 = time.monotonic()
    cur = copy.deepcopy(design)
    res, brk = eval_design(cur, fast=True)
    if not res.valid:
        return cur, res

    best = copy.deepcopy(cur)
    best_res = res

    def find_mirror_joint(jname, joints_dict):
        x, y = FIXED_COORDS[jname] if jname in FIXED_COORDS else joints_dict[jname]
        mx = round(48.0 - x, 1)
        my = round(y, 1)
        for k, (kx, ky) in FIXED_COORDS.items():
            if abs(kx - mx) < 0.05 and abs(ky - my) < 0.05:
                return k
        for k, (kx, ky) in joints_dict.items():
            if abs(kx - mx) < 0.05 and abs(ky - my) < 0.05:
                return k
        return None

    for step in range(max_steps):
        if time.monotonic() - t0 > time_limit:
            break

        # Inspect utilizations at current score + 1
        W_probe = max(21, best_res.score + 1)
        pull, push, ratio, disp = inspect_design(best, W_probe)

        # Group beams by edge
        edge_to_indices = {}
        for idx, (u, v, m) in enumerate(best["beams"]):
            key = (u, v) if (u, v) in edge_to_indices or (v, u) not in edge_to_indices else (v, u)
            edge_to_indices.setdefault(key, []).append(idx)

        # Rank edges by max ratio descending (bottlenecks) and ascending (slack donors)
        coords = dict(FIXED_COORDS)
        coords.update(best["joints"])
        edge_stats = []
        for key, idxs in edge_to_indices.items():
            u, v = key
            L = math.hypot(coords[v][0] - coords[u][0], coords[v][1] - coords[u][1])
            mats = sorted([best["beams"][i][2] for i in idxs])
            max_r = max(ratio[12 + i] for i in idxs)
            tot_pl = sum(pull[12 + i] for i in idxs)
            tot_ps = sum(push[12 + i] for i in idxs)
            cost = sum((1.0 if best["beams"][i][2] == "wood" else 5.0 if best["beams"][i][2] == "steel" else 1.5) * L for i in idxs)
            edge_stats.append((max_r, key, idxs, mats, L, cost, tot_pl, tot_ps))

        edge_stats.sort(key=lambda x: -x[0])

        improved = False

        # Try upgrading top-3 bottleneck edges (symmetrically!), funded by remaining budget or downgrading low-ratio edges!
        for b_rank in range(min(4, len(edge_stats))):
            max_r, key, idxs, mats, L, cur_edge_cost, tot_pl, tot_ps = edge_stats[b_rank]
            u, v = key
            mu = find_mirror_joint(u, best["joints"])
            mv = find_mirror_joint(v, best["joints"])
            mkey = None
            if mu and mv:
                if (mu, mv) in edge_to_indices and (mu, mv) != key:
                    mkey = (mu, mv)
                elif (mv, mu) in edge_to_indices and (mv, mu) != key:
                    mkey = (mv, mu)

            # Candidate upgraded bundles for this bottleneck edge
            nw = mats.count("wood")
            ns = mats.count("steel")
            nc = mats.count("cable")
            cand_bundles = []
            if tot_ps < 1e-3:
                # Pure tension edge!
                cand_bundles += [(0, 0, nc + 1), (nw + 1, ns, nc)]
                if nw > 0:
                    cand_bundles.append((nw - 1, ns, nc + 1))
            else:
                # Compression/mixed edge!
                cand_bundles += [(nw + 1, ns, nc), (0, ns + 1, 0)]
                if nw >= 3:
                    cand_bundles.append((0, ns + 1, nc))
                    cand_bundles.append((max(0, nw - 3), ns + 1, nc))

            for cnw, cns, cnc in cand_bundles:
                cand = copy.deepcopy(best)
                remove_set = set(idxs)
                if mkey:
                    remove_set.update(edge_to_indices[mkey])
                new_beams = [b for i, b in enumerate(cand["beams"]) if i not in remove_set]
                for target_uv in ([key, mkey] if mkey else [key]):
                    tu, tv = target_uv
                    for _ in range(cns): new_beams.append([tu, tv, "steel"])
                    for _ in range(cnw): new_beams.append([tu, tv, "wood"])
                    for _ in range(cnc): new_beams.append([tu, tv, "cable"])

                if len(new_beams) > 150:
                    continue
                cand["beams"] = new_beams

                # Check cost; if > 800, greedily downgrade/prune lowest-utilization edges!
                def calc_cost(bms):
                    s = 0.0
                    for bu, bv, bm in bms:
                        dL = math.hypot(coords[bv][0] - coords[bu][0], coords[bv][1] - coords[bu][1])
                        s += (1.0 if bm == "wood" else 5.0 if bm == "steel" else 1.5) * dL
                    return s

                ccost = calc_cost(cand["beams"])
                if ccost > 800.0:
                    # Try downgrading donor edges from lowest max_r upward
                    for d_r, d_key, d_idxs, d_mats, d_L, d_cost, d_pl, d_ps in reversed(edge_stats):
                        if ccost <= 800.0:
                            break
                        if d_key == key or d_key == mkey or d_r > 0.86:
                            continue
                        du, dv = d_key
                        dmu = find_mirror_joint(du, best["joints"])
                        dmv = find_mirror_joint(dv, best["joints"])
                        dmkey = None
                        if dmu and dmv:
                            if (dmu, dmv) in edge_to_indices and (dmu, dmv) != d_key: dmkey = (dmu, dmv)
                            elif (dmv, dmu) in edge_to_indices and (dmv, dmu) != d_key: dmkey = (dmv, dmu)
                        if dmkey in (key, mkey):
                            continue

                        dnw, dns, dnc = d_mats.count("wood"), d_mats.count("steel"), d_mats.count("cable")
                        down_opts = []
                        if dnc >= 2 and d_pl <= (dnc - 1) * 98.0:
                            down_opts.append((dnw, dns, dnc - 1))
                        if dnc == 1 and dnw == 0 and d_pl <= 38.5:
                            down_opts.append((1, 0, 0)) # 1 cable (1.5/m) -> 1 wood (1.0/m) when pull <= 38.5t!!
                        if dnc == 1 and dnw == 0 and d_pl < 15.0:
                            down_opts.append((0, 0, 0)) # drop optional low-force cable!
                        if dnw >= 2 and d_ps <= (dnw - 1) * min(40.0, 1000.0/(d_L*d_L)) * 0.95 and d_pl <= (dnw - 1) * 38.0:
                            down_opts.append((dnw - 1, dns, dnc))
                        if dns >= 1:
                            w_cap = min(40.0, 1000.0/(d_L*d_L))
                            need_w = max(1, int(math.ceil(max(d_ps / max(1.0, w_cap), d_pl / 40.0) * 1.03)))
                            if need_w <= 4:
                                down_opts.append((need_w, dns - 1, dnc))

                        for onw, ons, onc in down_opts:
                            trial_beams = [
                                b for b in cand["beams"]
                                if not ((b[0], b[1]) in (d_key, (dv, du), dmkey, (dmkey[1], dmkey[0]) if dmkey else None))
                            ]
                            for tuv in ([d_key, dmkey] if dmkey else [d_key]):
                                if tuv is None: continue
                                for _ in range(ons): trial_beams.append([tuv[0], tuv[1], "steel"])
                                for _ in range(onw): trial_beams.append([tuv[0], tuv[1], "wood"])
                                for _ in range(onc): trial_beams.append([tuv[0], tuv[1], "cable"])
                            # Clean unused joints
                            used_j = set()
                            for bu, bv, _ in trial_beams:
                                used_j.add(bu); used_j.add(bv)
                            trial_j = {jk: jv for jk, jv in cand["joints"].items() if jk in used_j}
                            tr_res, _ = eval_design({"joints": trial_j, "beams": trial_beams}, fast=True)
                            if tr_res.valid or tr_res.error_code == 10:
                                # Check it didn't hurt capacity below current best
                                cand["beams"] = trial_beams
                                cand["joints"] = trial_j
                                ccost = calc_cost(cand["beams"])
                                break

                used_j = set()
                for bu, bv, _ in cand["beams"]:
                    used_j.add(bu); used_j.add(bv)
                cand["joints"] = {jk: jv for jk, jv in cand["joints"].items() if jk in used_j}
                r_cand, _ = eval_design(cand, fast=True)
                if r_cand.valid and (
                    r_cand.score > best_res.score
                    or (r_cand.score == best_res.score and r_cand.continuous_first_fail > best_res.continuous_first_fail + 0.05)
                ):
                    best = cand
                    best_res = r_cand
                    improved = True
                    break
            if improved:
                break

        if improved:
            continue

        # Coordinate perturbation phase (symmetric joint moves!)
        jnames = list(best["joints"].keys())
        random.shuffle(jnames)
        for jn in jnames[:10]:
            if time.monotonic() - t0 > time_limit:
                break
            x, y = best["joints"][jn]
            if x > 24.05:
                continue
            mjn = find_mirror_joint(jn, best["joints"])
            deltas = [(0.0, -0.3), (0.0, 0.3), (-0.3, 0.0), (0.3, 0.0), (0.0, -0.1), (0.0, 0.1), (-0.1, 0.0), (0.1, 0.0)]
            random.shuffle(deltas)
            for dx, dy in deltas[:4]:
                if abs(x - 24.0) < 0.05 and dx != 0.0:
                    continue
                nx, ny = round(x + dx, 1), round(y + dy, 1)
                if ny < -12.0 or ny > 16.0 or (ny < 0 and (nx < 0.0 or nx > 48.0)):
                    continue
                cand = copy.deepcopy(best)
                cand["joints"][jn] = (nx, ny)
                if mjn and mjn != jn and mjn in cand["joints"]:
                    cand["joints"][mjn] = (round(48.0 - nx, 1), ny)
                r_cand, _ = eval_design(cand, fast=True)
                if r_cand.valid and (
                    r_cand.score > best_res.score
                    or (r_cand.score == best_res.score and r_cand.continuous_first_fail > best_res.continuous_first_fail + 0.02)
                ):
                    best = cand
                    best_res = r_cand
                    improved = True
                    break
            if improved:
                break

        if not improved and step > 30:
            break

    return best, best_res


if __name__ == "__main__":
    t_start = time.monotonic()
    cur_saved = json.load(open("bridge.json"))
    r_saved, _ = eval_design(cur_saved, fast=False)
    global_best_score = r_saved.score
    global_best_cost = r_saved.cost
    global_best_design = cur_saved
    print(f"Starting from saved bridge.json: {global_best_score} t (cost={global_best_cost:.1f})")

    candidates = []
    for n_haunch in [2, 3]:
        for sag in [11.4, 11.8, 12.0]:
            for cexp in [0.85, 1.0, 1.15]:
                for dstyle in ["x", "pratt"]:
                    j, e = build_parametric_underslung(n_haunch, sag, cexp, dstyle, 9.7)
                    best_loc = None
                    for W in range(300, 750, 12):
                        for saf in [1.005, 1.02]:
                            d = fsd_size_skeleton(j, e, W, n_iters=9, safety=saf)
                            if d is None:
                                continue
                            r, _ = eval_design(d, fast=True)
                            if r.valid and (best_loc is None or r.score > best_loc[0]):
                                best_loc = (r.score, r.continuous_first_fail, d, (n_haunch, sag, cexp, dstyle, W))
                    if best_loc:
                        candidates.append(best_loc)

    candidates.sort(key=lambda x: (-x[0], -x[1]))
    print(f"Grid search done in {time.monotonic()-t_start:.1f}s. Top 5 FSD seeds:")
    for sc, cff, d, meta in candidates[:5]:
        print(f"  seed {meta}: fast_score={sc} ({cff:.1f})")

    # Hillclimb top 4 seeds!
    for idx, (sc, cff, seed_d, meta) in enumerate(candidates[:4]):
        rem = max(4.0, 42.0 - (time.monotonic() - t_start))
        if time.monotonic() - t_start > 45.0:
            break
        opt_d, opt_r = bottleneck_hillclimb(seed_d, max_steps=350, time_limit=min(12.0, rem))
        rf, brk = eval_design(opt_d, fast=False)
        print(f"Hillclimbed #{idx} {meta}: {sc} -> FULL={rf.score} t (cost={rf.cost:.1f}, beams={len(opt_d['beams'])}, joints={len(opt_d['joints'])})")
        if rf.valid and (rf.score > global_best_score or (rf.score == global_best_score and rf.cost < global_best_cost - 0.05)):
            global_best_score = rf.score
            global_best_cost = rf.cost
            global_best_design = opt_d
            save_design(global_best_design, "bridge.json")
            print(f"  --> SAVED NEW BEST TO bridge.json: {global_best_score} t (cost {global_best_cost:.1f})!")
