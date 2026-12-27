import math
from bridge_lib import FIXED_COORDS, eval_design, inspect_design, save_design


def best_bundle_for_edge(L, req_pull, req_push, has_track=False, min_beams=1, cable_only=False):
    """Find cheapest parallel bundle (nw, ns, nc) satisfying strain-compatible req_pull & req_push."""
    if cable_only:
        nc = max(min_beams, int(math.ceil(req_pull / 100.0 - 1e-9)))
        if nc > 12:
            return None, 1e18
        return (0, 0, nc), 1.5 * nc * L

    w_push = min(40.0, 1000.0 / (L * L))
    s_push = min(200.0, 6000.0 / (L * L))

    best_cost = 1e18
    best = None

    max_ns = 5
    max_nw = 6
    max_nc = 8

    for ns in range(max_ns + 1):
        c_s = 5.0 * ns
        if c_s * L >= best_cost:
            break
        for nw in range(max_nw + 1):
            c_sw = c_s + 1.0 * nw
            if c_sw * L >= best_cost:
                break
            for nc in range(max_nc + 1):
                tot_n = ns + nw + nc
                if not has_track and tot_n < min_beams:
                    continue
                if tot_n > 10:
                    continue
                cost = (c_sw + 1.5 * nc) * L
                if cost >= best_cost:
                    break

                # Pull capacity
                ea_pull = (80000.0 if has_track else 0.0) + 10000.0 * nw + 80000.0 * ns + 20000.0 * nc
                eps_pull = 1e9
                if has_track:
                    eps_pull = min(eps_pull, 150.0 / 80000.0)
                if nw > 0:
                    eps_pull = min(eps_pull, 40.0 / 10000.0)
                if ns > 0:
                    eps_pull = min(eps_pull, 200.0 / 80000.0)
                if nc > 0:
                    eps_pull = min(eps_pull, 100.0 / 20000.0)
                cap_pull = (ea_pull * eps_pull) if ea_pull > 0 else 0.0
                if cap_pull < req_pull:
                    continue

                # Push capacity (cables slack)
                ea_push = (80000.0 if has_track else 0.0) + 10000.0 * nw + 80000.0 * ns
                eps_push = 1e9
                if has_track:
                    eps_push = min(eps_push, 150.0 / 80000.0)
                if nw > 0:
                    eps_push = min(eps_push, w_push / 10000.0)
                if ns > 0:
                    eps_push = min(eps_push, s_push / 80000.0)
                cap_push = (ea_push * eps_push) if ea_push > 0 else 0.0
                if cap_push < req_push:
                    continue

                best_cost = cost
                best = (nw, ns, nc)

    return best, best_cost


def fsd_size_skeleton(joints, skeleton_edges, W_target, n_iters=8, safety=1.015):
    """
    skeleton_edges: list of (u, v, mode)
      mode: 'any' (min 1 beam), 'opt' (min 0 beams), 'rigid' (min 1 wood/steel, no pure cable)
    Also automatically checks track pieces (T0..T12) for reinforcement!
    """
    all_coords = dict(FIXED_COORDS)
    for k, (x, y) in joints.items():
        all_coords[k] = (round(float(x), 1), round(float(y), 1))

    # Start with reasonable initial bundles
    track_edges = [(f"T{k}", f"T{k+1}") for k in range(12)]
    track_bundles = [(0, 0, 0) for _ in range(12)]
    edge_bundles = []
    for u, v, mode in skeleton_edges:
        if mode == "cable_only":
            edge_bundles.append((0, 0, 2))
        elif mode == "cable_opt":
            edge_bundles.append((0, 0, 1))
        elif mode == "steel_init" or mode == "rigid":
            edge_bundles.append((0, 1, 0))
        else:
            edge_bundles.append((1, 0, 0))

    best_design = None
    for it in range(n_iters):
        beams = []
        track_map = []
        for idx, (u, v) in enumerate(track_edges):
            nw, ns, nc = track_bundles[idx]
            start = len(beams)
            for _ in range(ns):
                beams.append([u, v, "steel"])
            for _ in range(nw):
                beams.append([u, v, "wood"])
            for _ in range(nc):
                beams.append([u, v, "cable"])
            track_map.append((start, len(beams)))

        edge_map = []
        for idx, (u, v, mode) in enumerate(skeleton_edges):
            nw, ns, nc = edge_bundles[idx]
            start = len(beams)
            for _ in range(ns):
                beams.append([u, v, "steel"])
            for _ in range(nw):
                beams.append([u, v, "wood"])
            for _ in range(nc):
                beams.append([u, v, "cable"])
            edge_map.append((start, len(beams)))

        if len(beams) > 150:
            return None

        # Filter unused user joints if any 'opt' edge became 0
        used = set()
        for u, v, _ in beams:
            used.add(u)
            used.add(v)
        active_joints = {k: val for k, val in joints.items() if k in used}
        design = {"joints": active_joints, "beams": beams}

        pull, push, ratio, max_disp = inspect_design(design, W_target)
        if max_disp > 5.0:
            return None
        best_design = design

        # Resize track reinforcements
        for idx, (u, v) in enumerate(track_edges):
            tot_pull = pull[idx]
            tot_push = push[idx]
            s_i, e_i = track_map[idx]
            for bi in range(s_i, e_i):
                tot_pull += pull[12 + bi]
                tot_push += push[12 + bi]
            b, _ = best_bundle_for_edge(4.0, tot_pull * safety, tot_push * safety, has_track=True, min_beams=0)
            if b is None:
                return None
            track_bundles[idx] = b

        # Resize skeleton edges
        for idx, (u, v, mode) in enumerate(skeleton_edges):
            x1, y1 = all_coords[u]
            x2, y2 = all_coords[v]
            L = math.hypot(x2 - x1, y2 - y1)
            s_i, e_i = edge_map[idx]
            tot_pull = sum(pull[12 + bi] for bi in range(s_i, e_i))
            tot_push = sum(push[12 + bi] for bi in range(s_i, e_i))
            is_cab = mode in ("cable_only", "cable_opt")
            min_b = 0 if mode in ("opt", "cable_opt") else 1
            req_ps = 0.0 if is_cab else max(tot_push * safety, 0.5 if mode == "rigid" else 0.0)
            b, _ = best_bundle_for_edge(
                L, tot_pull * safety, req_ps, has_track=False, min_beams=min_b, cable_only=is_cab
            )
            if b is None:
                return None
            edge_bundles[idx] = b

    return best_design


# --- TOPOLOGY A: Underslung Parabolic Cable-Truss + Abutment Struts ---
def build_underslung_v1(sag=11.8, end_y=5.2):
    """
    11 bottom chord nodes B1..B11 at x=4..44, parabolic sag down to -sag.
    Mid-vertical bracing nodes M2..M10 at half depth so every vertical strut has L <= 6.0m (<=5.0m for most)!
    And B1=(4, -end_y) supported directly from L2(0,-8)!
    WAIT: Look at B1=(4, -5.2) and L2=(0, -8.0): L2 is BELOW B1, so L2->B1 is a COMPRESSION strut while
    T0(0,0)->B1..B11 is the MAIN TENSION CABLE!!
    """
    joints = {}
    # Parabolic bottom cable y_b(x) anchored at T0(0,0) and T12(48,0)?
    # Wait: if anchored at T0(0,0) and T12(48,0), parabola is y(x) = -sag * (1 - ((x-24)/24)^2)
    yb = {}
    for k in range(1, 12):
        x = 4.0 * k
        u = (x - 24.0) / 24.0
        y = round(-sag * (1.0 - u * u), 1)
        yb[k] = y
        joints[f"B{k}"] = (x, y)

    # Mid-strut nodes where |y| > 5.0m so vertical struts don't buckle!
    has_mid = {}
    for k in range(1, 12):
        if abs(yb[k]) > 5.0:
            ym = round(0.5 * yb[k], 1)
            joints[f"M{k}"] = (4.0 * k, ym)
            has_mid[k] = True
        else:
            has_mid[k] = False

    edges = []
    # Main bottom tension cable T0 - B1 - B2 - ... - B11 - T12
    prev = "T0"
    for k in range(1, 12):
        cur = f"B{k}"
        edges.append((prev, cur, "cable_only"))
        prev = cur
    edges.append((prev, "T12", "cable_only"))

    # Vertical struts T_k -> (M_k) -> B_k
    for k in range(1, 12):
        if has_mid[k]:
            edges.append((f"T{k}", f"M{k}", "rigid"))
            edges.append((f"M{k}", f"B{k}", "rigid"))
        else:
            edges.append((f"T{k}", f"B{k}", "rigid"))

    # Horizontal bracing along mid-nodes + stiffening diagonals!
    # Brace M nodes horizontally so vertical struts cannot fold sideways!
    m_keys = [k for k in range(1, 12) if has_mid[k]]
    if m_keys:
        edges.append(("L1", f"M{m_keys[0]}", "rigid"))
        for i in range(len(m_keys) - 1):
            edges.append((f"M{m_keys[i]}", f"M{m_keys[i+1]}", "rigid"))
        edges.append((f"M{m_keys[-1]}", "R1", "rigid"))

    # Direct wall struts from L2/L1 to T1, B1, B2 and R2/R1 to T11, B11, B10!
    edges.append(("L1", "T1", "rigid"))
    edges.append(("L2", "B1", "rigid"))
    edges.append(("L2", "B2", "opt"))
    edges.append(("R1", "T11", "rigid"))
    edges.append(("R2", "B11", "rigid"))
    edges.append(("R2", "B10", "opt"))

    # Stiffening cross-diagonals (cables!) in panels to resist asymmetric train loading!
    for k in range(1, 11):
        edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
        edges.append((f"T{k+1}", f"B{k}", "cable_opt"))

    return joints, edges


# --- TOPOLOGY B: 21m-Rise Through-Arch (L2 -> crown -> R2) with Cable Hangers & Diagonals ---
def build_through_arch(crown_y=13.0):
    """
    15-panel arch from L2(0,-8) to R2(48,-8) with 14 arch joints A1..A14 so every segment is ~4.7m <= 5.0m!
    """
    joints = {}
    rise = crown_y - (-8.0)
    # Use slight cosine/arclength spacing so steep ends have smaller dx and every segment L <= 5.1m!
    n_seg = 15
    pts = []
    # oversample arc length
    dense = []
    s_acc = 0.0
    px, py = 0.0, -8.0
    for i in range(1001):
        x = 48.0 * i / 1000.0
        u = (x - 24.0) / 24.0
        y = crown_y - rise * u * u
        if i > 0:
            s_acc += math.hypot(x - px, y - py)
        dense.append((s_acc, x, y))
        px, py = x, y
    tot_s = s_acc

    idx_d = 0
    for k in range(1, n_seg):
        target_s = tot_s * k / n_seg
        while idx_d + 1 < len(dense) and dense[idx_d + 1][0] < target_s:
            idx_d += 1
        _, x, y = dense[idx_d]
        rx, ry = round(x, 1), round(y, 1)
        # Ensure symmetric
        pts.append((rx, ry))

    # Symmetrize pts exactly
    half = (n_seg - 1) // 2
    for k in range(half):
        rx, ry = pts[k]
        pts[n_seg - 2 - k] = (round(48.0 - rx, 1), ry)
    if (n_seg - 1) % 2 == 1:
        pts[half] = (24.0, round(crown_y, 1))

    for k, (rx, ry) in enumerate(pts, 1):
        joints[f"A{k}"] = (rx, ry)

    edges = []
    prev = "L2"
    for k in range(1, n_seg):
        cur = f"A{k}"
        edges.append((prev, cur, "steel_init"))
        prev = cur
    edges.append((prev, "R2", "steel_init"))

    # Connect each arch joint to nearest 2-3 track joints (and wall anchors near ends)
    for k in range(1, n_seg):
        ax, ay = joints[f"A{k}"]
        if ax < 6.0:
            edges.append((f"A{k}", "L1", "opt"))
            edges.append((f"A{k}", "T0", "opt"))
        if ax > 42.0:
            edges.append((f"A{k}", "R1", "opt"))
            edges.append((f"A{k}", "T12", "opt"))
        # Nearest track joints T1..T11
        dists = sorted([(abs(4.0 * tk - ax), tk) for tk in range(1, 12)])
        for _, tk in dists[:2]:
            mode = "any" if ay < 1.5 else "cable_only"
            edges.append((f"A{k}", f"T{tk}", mode))
        if dists[2][0] <= 7.5:
            edges.append((f"A{k}", f"T{dists[2][1]}", "cable_opt"))

    # Direct support for T1 and T11 from L1/R1 if helpful
    edges.append(("L1", "T1", "opt"))
    edges.append(("R1", "T11", "opt"))
    return joints, edges


# --- TOPOLOGY C: Abutment Fan + Long-Stay Underslung Cable Cradle ---
def build_cradle_underslung(sag=12.0):
    """
    T1, T2 supported by braced struts directly from L1/L2;
    T10, T11 supported by braced struts directly from R1/R2;
    T3..T9 (x=12..36) supported on deep underslung cable cradle anchored directly to T0(0,0) & T12(48,0)!
    Notice distance T0(0,0) -> B3(12, -9.8) is 15.5m <= 30m (pure straight tension cable, NO vertical needed at x=4,8)!
    """
    joints = {}
    # Side strut mid-bracing joints for T1, T2 and T10, T11:
    joints["SL1"] = (2.0, -4.0)   # mid of L2(0,-8)->T1(4,0), L=4.47m!
    joints["SL2"] = (4.0, -4.0)   # mid of L2(0,-8)->T2(8,0), L=5.66m (or (3.9,-4.1))
    joints["SR1"] = (46.0, -4.0)
    joints["SR2"] = (44.0, -4.0)

    # Central cradle B3..B9 at x=12, 16, 20, 24, 28, 32, 36
    # Funicular curve for 7 equal loads with anchor at (0,0) and (48,0) and y(24) = -sag:
    # Moment M(x) at x=12,16,20,24:
    # M(12) = 3.5*12 = 42
    # M(16) = 3.5*16 - 4 = 52
    # M(20) = 3.5*20 - 12 = 58
    # M(24) = 3.5*24 - 24 = 60
    m_vals = {3: 42.0, 4: 52.0, 5: 58.0, 6: 60.0, 7: 58.0, 8: 52.0, 9: 42.0}
    for k in range(3, 10):
        x = 4.0 * k
        yb = round(-sag * (m_vals[k] / 60.0), 1)
        joints[f"B{k}"] = (x, yb)
        # Split vertical into THREE segments <= 4.0m so WOOD (40t) & STEEL (200t) have 0 buckling penalty!
        y1 = round(yb / 3.0, 1)
        y2 = round(2.0 * yb / 3.0, 1)
        joints[f"U{k}"] = (x, y1)
        joints[f"V{k}"] = (x, y2)
    # Count joints: 4 + 7*3 = 25 joints! Well under 40!

    edges = []
    # Side struts
    edges += [
        ("L2", "SL1", "rigid"), ("SL1", "T1", "rigid"), ("L1", "SL1", "rigid"),
        ("L2", "SL2", "rigid"), ("SL2", "T2", "rigid"), ("SL1", "SL2", "rigid"), ("T1", "SL2", "rigid"),
        ("R2", "SR1", "rigid"), ("SR1", "T11", "rigid"), ("R1", "SR1", "rigid"),
        ("R2", "SR2", "rigid"), ("SR2", "T10", "rigid"), ("SR1", "SR2", "rigid"), ("T11", "SR2", "rigid"),
    ]

    # Main underslung cable T0 -> B3 -> B4 -> ... -> B9 -> T12
    edges.append(("T0", "B3", "cable_only"))
    for k in range(3, 9):
        edges.append((f"B{k}", f"B{k+1}", "cable_only"))
    edges.append(("B9", "T12", "cable_only"))

    # Optional secondary direct stays from T0/T12 to B4/B8
    edges.append(("T0", "B4", "cable_opt"))
    edges.append(("T12", "B8", "cable_opt"))

    # 3-tier verticals T_k -> U_k -> V_k -> B_k
    for k in range(3, 10):
        edges.append((f"T{k}", f"U{k}", "rigid"))
        edges.append((f"U{k}", f"V{k}", "rigid"))
        edges.append((f"V{k}", f"B{k}", "rigid"))

    # Horizontal bracing along U and V tiers anchored back to SL2/SR2!
    edges.append(("SL2", "U3", "rigid"))
    edges.append(("SL2", "V3", "rigid"))
    for k in range(3, 9):
        edges.append((f"U{k}", f"U{k+1}", "rigid"))
        edges.append((f"V{k}", f"V{k+1}", "rigid"))
    edges.append(("U9", "SR2", "rigid"))
    edges.append(("V9", "SR2", "rigid"))

    # Diagonal cable web across T3..T9 / B3..B9 to lock asymmetric deformation!
    for k in range(3, 9):
        edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
        edges.append((f"T{k+1}", f"B{k}", "cable_opt"))
    edges.append(("T2", "B3", "cable_opt"))
    edges.append(("T10", "B9", "cable_opt"))

    return joints, edges


# --- TOPOLOGY D: Cable-Stayed Towers + Abutment Struts ---
def build_cable_stayed(th=16.0):
    joints = {
        "LT1": (0.0, 5.3), "LT2": (0.0, 10.7), "LT3": (0.0, th),
        "RT1": (48.0, 5.3), "RT2": (48.0, 10.7), "RT3": (48.0, th),
        "SL1": (2.0, -4.0), "SL2": (4.0, -4.0),
        "SR1": (46.0, -4.0), "SR2": (44.0, -4.0),
    }
    edges = [
        ("T0", "LT1", "rigid"), ("LT1", "LT2", "rigid"), ("LT2", "LT3", "rigid"),
        ("LT1", "T1", "rigid"), ("LT2", "T1", "rigid"),
        ("LB", "LT3", "cable_only"), ("LB", "LT2", "cable_opt"),
        ("T12", "RT1", "rigid"), ("RT1", "RT2", "rigid"), ("RT2", "RT3", "rigid"),
        ("RT1", "T11", "rigid"), ("RT2", "T11", "rigid"),
        ("RB", "RT3", "cable_only"), ("RB", "RT2", "cable_opt"),
        # Wall struts for T1, T2 and T10, T11
        ("L2", "SL1", "rigid"), ("SL1", "T1", "rigid"), ("L1", "SL1", "rigid"),
        ("L2", "SL2", "rigid"), ("SL2", "T2", "rigid"), ("SL1", "SL2", "rigid"), ("T1", "SL2", "rigid"),
        ("R2", "SR1", "rigid"), ("SR1", "T11", "rigid"), ("R1", "SR1", "rigid"),
        ("R2", "SR2", "rigid"), ("SR2", "T10", "rigid"), ("SR1", "SR2", "rigid"), ("T11", "SR2", "rigid"),
    ]
    # Stay cables from LT3 to T3..T6 and RT3 to T6..T9
    for k in range(3, 7):
        edges.append(("LT3", f"T{k}", "cable_only"))
    for k in range(6, 10):
        edges.append(("RT3", f"T{k}", "cable_only"))
    edges.append(("LT3", "RT3", "cable_opt"))
    return joints, edges


if __name__ == "__main__":
    best_overall = (0, None, None)
    for name, builder in [
        ("Underslung_V1", lambda: build_underslung_v1(11.8)),
        ("Through_Arch_13", lambda: build_through_arch(13.0)),
        ("Through_Arch_15", lambda: build_through_arch(15.5)),
        ("Cradle_Underslung", lambda: build_cradle_underslung(12.0)),
        ("Cable_Stayed_16", lambda: build_cable_stayed(16.0)),
    ]:
        joints, edges = builder()
        best_score = 0
        best_d = None
        for W in range(200, 950, 15):
            d = fsd_size_skeleton(joints, edges, W, n_iters=7, safety=1.02)
            if d is None:
                continue
            res, brk = eval_design(d, fast=True)
            if res.valid and res.score > best_score:
                best_score = res.score
                best_cost = res.cost
                best_d = (W, d, res)
        if best_d:
            W_t, d, r = best_d
            # Verify with full sequential simulator!
            r_full, brk_full = eval_design(d, fast=False)
            print(
                f"{name:20s}: target={W_t} -> FULL score={r_full.score} t (fast={r.score}), "
                f"cost={r_full.cost:.1f}, joints={len(d['joints'])}, beams={len(d['beams'])}, "
                f"disp={r_full.max_disp_at_pass:.3f}m, fail_mode={r_full.fail_mode}, first_brk={r_full.first_broken}"
            )
            if r_full.score > best_overall[0]:
                best_overall = (r_full.score, name, d, brk_full)
        else:
            print(f"{name:20s}: no valid <800 design found")

    if best_overall[1] is not None:
        save_design(best_overall[2], "bridge.json")
        print(f"\nSaved {best_overall[1]} with score={best_overall[0]} t, broken={best_overall[3][:10]} to bridge.json")
