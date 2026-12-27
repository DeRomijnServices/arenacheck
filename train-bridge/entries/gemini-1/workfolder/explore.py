import math
import json
import time
import numpy as np
import sim_py


def edge_len(joints, u, v):
    fixed = {
        "T0": (0.0, 0.0), "T1": (4.0, 0.0), "T2": (8.0, 0.0), "T3": (12.0, 0.0),
        "T4": (16.0, 0.0), "T5": (20.0, 0.0), "T6": (24.0, 0.0), "T7": (28.0, 0.0),
        "T8": (32.0, 0.0), "T9": (36.0, 0.0), "T10": (40.0, 0.0), "T11": (44.0, 0.0),
        "T12": (48.0, 0.0),
        "L1": (0.0, -4.0), "R1": (48.0, -4.0),
        "L2": (0.0, -8.0), "R2": (48.0, -8.0),
        "LB": (-12.0, 0.0), "RB": (60.0, 0.0),
    }
    x1, y1 = joints[u] if u in joints else fixed[u]
    x2, y2 = joints[v] if v in joints else fixed[v]
    x1, y1 = round(x1, 1), round(y1, 1)
    x2, y2 = round(x2, 1), round(y2, 1)
    return math.hypot(x2 - x1, y2 - y1)


def get_bundle_options(L, allow_zero=False, cable_ok=True):
    """Returns list of (cost_per_m, materials_list) sorted by cost."""
    opts = []
    if allow_zero:
        opts.append((0.0, []))
    # Pure wood 1..5
    for kw in range(1, 6):
        opts.append((1.0 * kw, ["wood"] * kw))
    # Pure steel 1..4
    for ks in range(1, 5):
        opts.append((5.0 * ks, ["steel"] * ks))
    # Steel + wood hybrids
    for ks in range(1, 4):
        for kw in range(1, 5):
            opts.append((5.0 * ks + 1.0 * kw, ["steel"] * ks + ["wood"] * kw))
    if cable_ok:
        for kc in range(1, 8):
            opts.append((1.5 * kc, ["cable"] * kc))
        # Wood + cable hybrids (great for light push + heavy pull!)
        for kw in range(1, 3):
            for kc in range(1, 5):
                opts.append((1.0 * kw + 1.5 * kc, ["wood"] * kw + ["cable"] * kc))
    opts.sort(key=lambda x: (x[0], len(x[1])))
    return opts


def bundle_capacities(L, mats):
    if not mats:
        return 0.0, 0.0
    nw = mats.count("wood")
    ns = mats.count("steel")
    nc = mats.count("cable")
    w_push = min(40.0, 1000.0 / (L * L))
    s_push = min(200.0, 6000.0 / (L * L))

    # Pull capacity before first member breaks:
    # EA_tot = nw*10000 + ns*80000 + nc*20000
    # Yield delta/L = min of: wood (40/10000=0.004), steel (200/80000=0.0025), cable (100/20000=0.005)
    EA_pull = nw * 10000.0 + ns * 80000.0 + nc * 20000.0
    eps_pull = 1.0
    if nw > 0: eps_pull = min(eps_pull, 40.0 / 10000.0)
    if ns > 0: eps_pull = min(eps_pull, 200.0 / 80000.0)
    if nc > 0: eps_pull = min(eps_pull, 100.0 / 20000.0)
    cap_pull = EA_pull * eps_pull if EA_pull > 0 else 0.0

    # Push capacity (cables go slack, EA_push = nw*10000 + ns*80000)
    EA_push = nw * 10000.0 + ns * 80000.0
    if EA_push == 0:
        cap_push = 0.0
    else:
        eps_push = 1.0
        if nw > 0: eps_push = min(eps_push, w_push / 10000.0)
        if ns > 0: eps_push = min(eps_push, s_push / 80000.0)
        cap_push = EA_push * eps_push
    return cap_pull, cap_push


def auto_size_bridge(joints, edges, sym_groups=None, budget=799.9, max_beams=150):
    """
    edges: list of (u, v, initial_mats, allow_zero)
    sym_groups: list of lists of edge indices that should share the same bundle (for symmetry & speed!)
    """
    n_e = len(edges)
    Ls = [edge_len(joints, u, v) for (u, v, _, _) in edges]
    if any(L < 0.5001 or L > 29.999 for L in Ls):
        bad = [(edges[i][0], edges[i][1], Ls[i]) for i in range(n_e) if Ls[i] < 0.5001 or Ls[i] > 29.999]
        return None, f"Bad edge lengths: {bad}"

    if sym_groups is None:
        sym_groups = [[i] for i in range(n_e)]

    bundles = [list(edges[i][2]) for i in range(n_e)]
    opts_per_group = []
    for grp in sym_groups:
        i0 = grp[0]
        L0 = Ls[i0]
        allow_z = all(edges[i][3] for i in grp)
        opts_per_group.append(get_bundle_options(L0, allow_zero=allow_z, cable_ok=True))

    def make_design(cur_bundles):
        beams = []
        edge_to_beam_idxs = [[] for _ in range(n_e)]
        for ei, (u, v, _, _) in enumerate(edges):
            for m in cur_bundles[ei]:
                edge_to_beam_idxs[ei].append(len(beams))
                beams.append([u, v, m])
        return {"joints": joints, "beams": beams}, edge_to_beam_idxs

    def current_cost_and_count(cur_bundles):
        c = sum(Ls[i] * sum({"wood": 1.0, "steel": 5.0, "cable": 1.5}[m] for m in cur_bundles[i]) for i in range(n_e))
        cnt = sum(len(cur_bundles[i]) for i in range(n_e))
        return c, cnt

    # Step 1: Ensure initial bundles fit budget, otherwise shrink to 1 wood / 1 cable
    cost, cnt = current_cost_and_count(bundles)
    if cost > budget or cnt > max_beams:
        for grp in sym_groups:
            for i in grp:
                m0 = "cable" if ("cable" in bundles[i] and "wood" not in bundles[i] and "steel" not in bundles[i]) else "wood"
                bundles[i] = [m0]

    # Step 2: Greedy bottleneck upgrading + downgrading over-designed members!
    # At probe weight W_probe, find worst edge group, upgrade it to cheapest option that reduces its ratio!
    best_design = None
    best_score = -1

    for outer in range(120):
        des, e2b = make_design(bundles)
        res = sim_py.evaluate_design(des)
        if not res["valid"]:
            return None, res["error"]
        sc = res["score"]
        if sc > best_score:
            best_score = sc
            best_design = des
        if sc >= 2000:
            break

        W_probe = max(20, sc + 2)
        det = sim_py.detail_at_weight(des, W_probe)
        if not det["valid"]:
            break

        cost, cnt = current_cost_and_count(bundles)

        # Compute max ratio and signed force demand for each symmetry group
        grp_ratios = []
        grp_forces = [] # (max_pull_total, max_push_total) on edge
        for gi, grp in enumerate(sym_groups):
            rmax = 0.0
            fpull = 0.0
            fpush = 0.0
            for ei in grp:
                bidxs = e2b[ei]
                if not bidxs:
                    continue
                for bi in bidxs:
                    r = det["beam_ratios"][bi]
                    if r > rmax:
                        rmax = r
                # Approximate total force across parallel bundle from peak forces
                # Wait: sum positive forces, sum negative forces
                f_pos = sum(max(0.0, det["beam_forces"][bi]) for bi in bidxs)
                f_neg = sum(max(0.0, -det["beam_forces"][bi]) for bi in bidxs)
                fpull = max(fpull, f_pos)
                fpush = max(fpush, f_neg)
            grp_ratios.append(rmax)
            grp_forces.append((fpull, fpush))

        # Check if track broke or displacement > 1m!
        max_track_r = max(det["track_ratios"])
        if det["max_disp"] > 1.00001 and max(grp_ratios) <= 1.00001:
            # Stiffness limited! Upgrade highest-strain / cheapest EA/cost group
            pass

        # Find worst group with ratio > 1.0 (or highest ratio overall)
        order = sorted(range(len(sym_groups)), key=lambda g: grp_ratios[g], reverse=True)
        upgraded = False

        for gi in order[:6]:
            if grp_ratios[gi] < 0.85 and det["max_disp"] <= 1.0:
                continue
            grp = sym_groups[gi]
            L0 = Ls[grp[0]]
            L_grp_sum = sum(Ls[i] for i in grp)
            cur_m = bundles[grp[0]]
            cur_c_pm = sum({"wood": 1.0, "steel": 5.0, "cable": 1.5}[m] for m in cur_m)
            cur_pull, cur_push = bundle_capacities(L0, cur_m)
            req_pull, req_push = grp_forces[gi]
            # Target 12% more capacity than current demand
            tgt_pull = max(req_pull * 1.08, cur_pull * 1.15 if req_pull >= req_push else req_pull * 1.02)
            tgt_push = max(req_push * 1.08, cur_push * 1.15 if req_push > req_pull else req_push * 1.02)
            if req_push < 0.05:
                tgt_push = 0.0

            best_opt = None
            for c_pm, mats in opts_per_group[gi]:
                dcost = (c_pm - cur_c_pm) * L_grp_sum
                dcnt = (len(mats) - len(cur_m)) * len(grp)
                if cost + dcost > budget or cnt + dcnt > max_beams:
                    continue
                cpull, cpush = bundle_capacities(L0, mats)
                if cpull >= tgt_pull and cpush >= tgt_push and (cpull > cur_pull + 1e-3 or cpush > cur_push + 1e-3):
                    # Verify it doesn't fold up
                    old_b = [bundles[i] for i in grp]
                    for i in grp: bundles[i] = list(mats)
                    tdes, _ = make_design(bundles)
                    tres = sim_py.detail_at_weight(tdes, W_probe)
                    if tres["valid"] and tres["overall"] < det["overall"] - 1e-5:
                        best_opt = mats
                        break
                    for idx_in_g, i in enumerate(grp): bundles[i] = old_b[idx_in_g]
            if best_opt is not None:
                upgraded = True
                break

        if upgraded:
            continue

        # If we couldn't upgrade due to budget/beams, try DOWNGRADING the most under-utilized group to free budget!
        freed = False
        low_order = sorted(range(len(sym_groups)), key=lambda g: grp_ratios[g])
        for gi in low_order:
            if grp_ratios[gi] > 0.68:
                break
            grp = sym_groups[gi]
            L0 = Ls[grp[0]]
            cur_m = bundles[grp[0]]
            if not cur_m:
                continue
            cur_c_pm = sum({"wood": 1.0, "steel": 5.0, "cable": 1.5}[m] for m in cur_m)
            req_pull, req_push = grp_forces[gi]
            # Look for a cheaper option that still comfortably holds req_pull*1.18, req_push*1.18
            for c_pm, mats in opts_per_group[gi]:
                if c_pm >= cur_c_pm - 1e-6:
                    continue
                cpull, cpush = bundle_capacities(L0, mats)
                if (len(mats) == 0 and grp_ratios[gi] < 0.15) or (cpull >= req_pull * 1.18 and cpush >= req_push * 1.18):
                    old_b = [bundles[i] for i in grp]
                    for i in grp: bundles[i] = list(mats)
                    tdes, _ = make_design(bundles)
                    tres = sim_py.detail_at_weight(tdes, W_probe)
                    if tres["valid"] and tres["overall"] <= max(1.00001, det["overall"] * 1.01):
                        freed = True
                        break
                    for idx_in_g, i in enumerate(grp): bundles[i] = old_b[idx_in_g]
            if freed:
                break

        if not freed:
            break

    return best_design, best_score
