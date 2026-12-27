import math
import time
import sim_py
from explore import edge_len


def homogeneous_options(L, allow_zero=False, mode="any"):
    """
    Clean, strain-compatible bundle options for an edge of length L:
    - Homogeneous k * wood (1..5)
    - Homogeneous k * steel (1..5)
    - Homogeneous k * cable (1..9)
    - Plus 1 wood + k cable ONLY when needed for light push + heavy pull? Actually, in progressive collapse,
      Wait: if 1 wood + 2 cables gets pulled past strain=0.004, the wood breaks cleanly AND the 2 cables SURVIVE up to 200 t!!
      WAIT A SECOND! Earlier beam 90 was 1 wood + 1 cable (which only left 1 cable = 100t < 120t!). With >=2 cables, breaking the 1 wood leaves 200t!
      Still, homogeneous bundles first are much cleaner and waste zero budget on sacrificial wood!
    """
    opts = []
    if allow_zero:
        opts.append((0.0, []))
    if mode in ("any", "comp", "track"):
        max_w = 4 if L <= 5.48 else 3
        for kw in range(1, max_w + 1):
            opts.append((1.0 * kw, ["wood"] * kw))
        for ks in range(1, 7):
            opts.append((5.0 * ks, ["steel"] * ks))
    if mode in ("any", "cable", "track"):
        for kc in range(1, 12):
            opts.append((1.5 * kc, ["cable"] * kc))
    if mode == "any":
        # Bidirectional alternating web: 1 wood (for <=40t push) + k cables (for 100*k pull; even if wood breaks at high pull, wait - if wood breaks at high pull, it won't be there for push on the next crossing! So use pure wood or pure steel for alternating push/pull!)
        pass
    # Deduplicate and sort by cost per m, then fewer beams
    opts.sort(key=lambda x: (round(x[0], 4), len(x[1])))
    return opts


def size_from_minimal(joints, edges, sym_groups, budget=799.95, max_beams=150, max_iters=400):
    """
    edges: list of (u, v, mode, allow_zero)
      mode in {"comp", "cable", "any", "track"}
    Starts from minimal valid skeleton (0 if allow_zero, else 1 wood or 1 cable) and greedily upgrades the true bottleneck!
    """
    n_e = len(edges)
    Ls = [edge_len(joints, u, v) for (u, v, _, _) in edges]
    for i, L in enumerate(Ls):
        if L < 0.5001 or L > 29.999:
            return None, f"Edge {edges[i][:2]} length {L:.3f} invalid"

    # Map track segments (T_i, T_{i+1}) to their edge group if included
    track_to_group = {}
    for gi, grp in enumerate(sym_groups):
        for ei in grp:
            u, v, mode, _ = edges[ei]
            if mode == "track":
                # Find which track index 0..11
                if u.startswith("T") and v.startswith("T"):
                    iu, iv = int(u[1:]), int(v[1:])
                    if abs(iu - iv) == 1:
                        track_to_group[min(iu, iv)] = gi

    opts_per_group = []
    bundles = [[] for _ in range(n_e)]
    for gi, grp in enumerate(sym_groups):
        i0 = grp[0]
        L0 = Ls[i0]
        _, _, mode, az = edges[i0]
        opts = homogeneous_options(L0, allow_zero=az, mode=mode)
        opts_per_group.append(opts)
        init_m = [] if az else (["cable"] if mode == "cable" else ["wood"])
        for ei in grp:
            bundles[ei] = list(init_m)

    def make_design(cur_b):
        beams = []
        e2b = [[] for _ in range(n_e)]
        for ei, (u, v, _, _) in enumerate(edges):
            for m in cur_b[ei]:
                e2b[ei].append(len(beams))
                beams.append([u, v, m])
        return {"joints": joints, "beams": beams}, e2b

    # Check if minimal skeleton folds up; if so, activate allow_zero edges with 1 wood/cable until valid
    des, _ = make_design(bundles)
    ev0 = sim_py.evaluate_design(des)
    if not ev0["valid"]:
        for gi, grp in enumerate(sym_groups):
            i0 = grp[0]
            if not bundles[i0] and edges[i0][2] != "track":
                m0 = "cable" if edges[i0][2] == "cable" else "wood"
                for ei in grp:
                    bundles[ei] = [m0]
        des, _ = make_design(bundles)
        ev0 = sim_py.evaluate_design(des)
        if not ev0["valid"]:
            return None, f"Folds up even with all edges: {ev0['error']}"

    def calc_cost_cnt(cur_b):
        c = 0.0
        cnt = 0
        for ei in range(n_e):
            L = Ls[ei]
            for m in cur_b[ei]:
                c += L * (1.0 if m == "wood" else (5.0 if m == "steel" else 1.5))
                cnt += 1
        return c, cnt

    best_des = des
    best_score = ev0["score"]

    for it in range(max_iters):
        des, e2b = make_design(bundles)
        cost, cnt = calc_cost_cnt(bundles)
        ev = sim_py.evaluate_design(des)
        if not ev["valid"]:
            break
        if ev["score"] > best_score:
            best_score = ev["score"]
            best_des = des
        if ev["score"] >= 2000:
            break

        W_probe = max(20, ev["score"] + 1)
        det = sim_py.detail_at_weight(des, W_probe)
        if not det["valid"]:
            break

        # Rank groups by max stress ratio (including track_ratios for track reinforcement groups!)
        grp_max_r = [0.0] * len(sym_groups)
        grp_has_push = [False] * len(sym_groups)
        grp_has_pull = [False] * len(sym_groups)

        for t_idx, tr in enumerate(det["track_ratios"]):
            if t_idx in track_to_group:
                gi = track_to_group[t_idx]
                if tr > grp_max_r[gi]:
                    grp_max_r[gi] = tr
                tf = det["track_forces"][t_idx]
                if tf > 1.0: grp_has_pull[gi] = True
                if tf < -1.0: grp_has_push[gi] = True

        for gi, grp in enumerate(sym_groups):
            for ei in grp:
                for bi in e2b[ei]:
                    r = det["beam_ratios"][bi]
                    f = det["beam_forces"][bi]
                    if r > grp_max_r[gi]:
                        grp_max_r[gi] = r
                    if f > 0.5:
                        grp_has_pull[gi] = True
                    if f < -0.5:
                        grp_has_push[gi] = True

        # Determine candidate groups to upgrade
        cand_groups = sorted(range(len(sym_groups)), key=lambda g: grp_max_r[g], reverse=True)

        # If displacement > 1.00001 and max stress <= 1.00001, rank all active groups by stiffness/cost sensitivity
        disp_fail = (det["max_disp"] > 1.00001 and max(grp_max_r) <= 1.00001 and max(det["track_ratios"]) <= 1.00001)

        upgraded = False
        search_list = cand_groups[:8] if not disp_fail else [g for g in cand_groups if grp_max_r[g] > 0.25][:15]

        best_move = None # (improvement_per_coin, gi, new_mats)

        for gi in search_list:
            if not disp_fail and grp_max_r[gi] < 0.90:
                continue
            grp = sym_groups[gi]
            L_sum = sum(Ls[ei] for ei in grp)
            cur_m = bundles[grp[0]]
            cur_cpm = sum(1.0 if m == "wood" else (5.0 if m == "steel" else 1.5) for m in cur_m)

            # Try next several costlier options for group gi
            tried = 0
            for cpm, mats in opts_per_group[gi]:
                if cpm <= cur_cpm + 1e-6 and mats == cur_m:
                    continue
                # Allow same-cost swap e.g. 5 wood -> 1 steel, or slightly higher cost
                if cpm < cur_cpm - 1e-6:
                    continue
                if cpm == cur_cpm and mats == cur_m:
                    continue
                # Skip pure cable if group needs push (unless track)
                if grp_has_push[gi] and edges[grp[0]][2] != "track" and all(m == "cable" for m in mats):
                    continue
                dcost = (cpm - cur_cpm) * L_sum
                dcnt = (len(mats) - len(cur_m)) * len(grp)
                if cost + dcost > budget or cnt + dcnt > max_beams:
                    continue
                if dcost < 0:
                    continue

                # Test this move at W_probe!
                old_m = [bundles[ei] for ei in grp]
                for ei in grp:
                    bundles[ei] = list(mats)
                tdes, te2b = make_design(bundles)
                tdet = sim_py.detail_at_weight(tdes, W_probe)
                for k_i, ei in enumerate(grp):
                    bundles[ei] = old_m[k_i]

                if not tdet["valid"]:
                    continue

                # Measure reduction in bottleneck!
                if disp_fail:
                    gain = det["max_disp"] - tdet["max_disp"]
                else:
                    # Check if this group's ratio dropped AND overall didn't blow up
                    new_gr = 0.0
                    if edges[grp[0]][2] == "track":
                        for t_idx, g_idx in track_to_group.items():
                            if g_idx == gi:
                                new_gr = max(new_gr, tdet["track_ratios"][t_idx])
                    for ei in grp:
                        for bi in te2b[ei]:
                            new_gr = max(new_gr, tdet["beam_ratios"][bi])
                    gain = grp_max_r[gi] - new_gr

                if gain > 0.02:
                    tried += 1
                    eff = gain / max(0.5, dcost)
                    # Prefer the CHEAPEST option that pushes new_gr <= 0.96!
                    if not disp_fail and new_gr <= 0.97:
                        eff += 100.0 / max(1.0, dcost)
                    if best_move is None or eff > best_move[0]:
                        best_move = (eff, gi, mats)
                    if not disp_fail and new_gr <= 0.95 and tried >= 2:
                        break

        if best_move is not None:
            _, gi, mats = best_move
            for ei in sym_groups[gi]:
                bundles[ei] = list(mats)
            upgraded = True
        else:
            # Try pruning any allow_zero edge with ratio < 0.20 to free budget!
            pruned = False
            for gi in reversed(cand_groups):
                grp = sym_groups[gi]
                if not bundles[grp[0]] or grp_max_r[gi] > 0.35:
                    continue
                if not edges[grp[0]][3]:
                    continue
                old_m = [bundles[ei] for ei in grp]
                for ei in grp:
                    bundles[ei] = []
                tdes, _ = make_design(bundles)
                tev = sim_py.evaluate_design(tdes)
                if tev["valid"] and tev["score"] >= best_score:
                    pruned = True
                    break
                for k_i, ei in enumerate(grp):
                    bundles[ei] = old_m[k_i]
            if not pruned:
                break

    des, _ = make_design(bundles)
    ev = sim_py.evaluate_design(des)
    if ev["valid"] and ev["score"] > best_score:
        best_score = ev["score"]
        best_des = des
    return best_des, best_score
