import math
from bridge_lib import FIXED_COORDS, eval_design, inspect_design, save_design
from explore import best_bundle_for_edge, fsd_size_skeleton


def build_cradle_v2(sag=12.0, include_x_diag=True, include_radial=True):
    """
    Fixed Cradle Underslung:
    - T1, T2 completely isolated on their own wall struts to L1/L2 (and T10, T11 to R1/R2)!
      Even better: put SL2 at (3.8, -4.0) or split L2->T2 with 2 joints or let steel take L=5.66m (187.5t)!
    - Central cradle B3..B9 anchored ONLY to T0, L1, L2 and T12, R1, R2! ZERO load dumped on T1, T2, T10, T11!
    """
    joints = {
        "SL1": (2.0, -4.0),
        "SL2": (4.0, -4.0),
        "SR1": (46.0, -4.0),
        "SR2": (44.0, -4.0),
    }
    m_vals = {3: 42.0, 4: 52.0, 5: 58.0, 6: 60.0, 7: 58.0, 8: 52.0, 9: 42.0}
    for k in range(3, 10):
        x = 4.0 * k
        yb = round(-sag * (m_vals[k] / 60.0), 1)
        joints[f"B{k}"] = (x, yb)
        joints[f"U{k}"] = (x, round(yb / 3.0, 1))
        joints[f"V{k}"] = (x, round(2.0 * yb / 3.0, 1))

    edges = [
        # Completely independent side struts for T1, T2 and T10, T11!
        ("L2", "SL1", "rigid"), ("SL1", "T1", "rigid"), ("L1", "SL1", "rigid"),
        ("L2", "SL2", "rigid"), ("SL2", "T2", "rigid"), ("SL1", "SL2", "rigid"), ("T1", "SL2", "opt"),
        ("R2", "SR1", "rigid"), ("SR1", "T11", "rigid"), ("R1", "SR1", "rigid"),
        ("R2", "SR2", "rigid"), ("SR2", "T10", "rigid"), ("SR1", "SR2", "rigid"), ("T11", "SR2", "opt"),
    ]

    # Main underslung cable T0 -> B3..B9 -> T12
    edges.append(("T0", "B3", "cable_only"))
    for k in range(3, 9):
        edges.append((f"B{k}", f"B{k+1}", "cable_only"))
    edges.append(("B9", "T12", "cable_only"))

    if include_radial:
        for k in [4, 5, 6, 7]:
            yb = joints[f"B{k}"][1]
            if math.hypot(4.0 * k, yb) <= 29.95:
                edges.append(("T0", f"B{k}", "cable_opt"))
            if math.hypot(48.0 - 4.0 * k, yb) <= 29.95:
                edges.append(("T12", f"B{k}", "cable_opt"))

    # 3-tier verticals T_k -> U_k -> V_k -> B_k
    for k in range(3, 10):
        edges.append((f"T{k}", f"U{k}", "rigid"))
        edges.append((f"U{k}", f"V{k}", "rigid"))
        edges.append((f"V{k}", f"B{k}", "rigid"))

    # Brace U3..U9 and V3..V9 directly to IMMOVABLE ROCK L1/R1 and L2/R2! (L = 12.0m wood tension/brace? Wait: L1(0,-4)->U3(12,-2.8) is 12.06m!)
    # Even better: triangulate U_k and V_k locally to adjacent vertical joints (L = 4.5m!!) so NO 12m beam is needed!!
    # Look! If U3 is connected to T4 (L = 4.9m!) or U3-U4 (4.0m) + T3-U4 (5.0m!), U_k and V_k are braced locally to the rigid track T3..T9!
    for k in range(3, 9):
        edges.append((f"U{k}", f"U{k+1}", "rigid"))
        edges.append((f"V{k}", f"V{k+1}", "rigid"))
    # Anchor U and V horizontally at midspan or ends with ONE short diagonal to track/bottom:
    edges.append(("T3", "U4", "rigid"))
    edges.append(("T9", "U8", "rigid"))
    edges.append(("B3", "V4", "rigid"))
    edges.append(("B9", "V8", "rigid"))

    if include_x_diag:
        for k in range(3, 9):
            edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
            edges.append((f"T{k+1}", f"B{k}", "cable_opt"))

    return joints, edges


def build_full_span_underslung_v2(sag=12.0, n_side_direct=3):
    """
    What if T1, T2, AND T3 (and T9, T10, T11) are supported by a clean triangulated rock-wall fan from L1/L2 (and R1/R2),
    leaving ONLY 5 central joints T4, T5, T6, T7, T8 (x = 16, 20, 24, 28, 32) on the central underslung cable?!
    LET'S CHECK JOINT COUNT:
    - Left fan for T1, T2, T3:
      SL1=(2.0,-4.0), SL2=(4.0,-4.0), SL3a=(4.0,-5.3), SL3b=(8.0,-2.7) -> every strut segment <= 4.8m!! (ZERO buckling!)
      Wait: even simpler! Put a grid/truss in the triangle (0,-8)-(0,0)-(12,0):
      A1=(4.0, -5.3), A2=(8.0, -2.7), M1=(2.0, -4.0)!
      Check distances along L2(0,-8) -> A1(4,-5.3) -> A2(8,-2.7) -> T3(12,0):
      each segment has dx=4.0, dy=2.67 -> L = sqrt(16 + 7.1) = 4.81 m <= 5.0 m!! FULL 40t wood / 200t steel!!
      AND A1(4,-5.3) is RIGHT BELOW T1(4,0) (distance 5.3m, or A1=(4,-4.9) -> 4.9m vertical to T1, 4.95m to L2!)
      AND A2(8,-2.6) is RIGHT BELOW T2(8,0) (distance 2.6m vertical to T2!)!
      WAIT A SECOND!! LOOK AT THAT CANTILEVER ARCH-STRUT `L2(0,-8) -> A1(4,-5.0) -> A2(8,-2.5) -> T3(12,0)`!!
      IT SUPPORTS **ALL THREE** JOINTS `T1, T2, T3` SIMULTANEOUSLY WITH ONLY **TWO** USER JOINTS (`A1, A2`) PER SIDE!!
    """
    joints = {
        # Left 3-panel arch-haunch supporting T1, T2, T3 with ONLY 2 joints!
        "AL1": (4.0, -5.0),   # L2(0,-8)->AL1: L=5.00m! T1(4,0)->AL1: L=5.00m! L1(0,-4)->AL1: L=4.12m!
        "AL2": (8.0, -2.5),   # AL1->AL2: L=4.72m! T2(8,0)->AL2: L=2.50m! AL2->T3(12,0): L=4.72m!
        # Right 3-panel arch-haunch supporting T11, T10, T9 with ONLY 2 joints!
        "AR1": (44.0, -5.0),
        "AR2": (40.0, -2.5),
    }
    # ONLY 5 central joints T4..T8 (x = 16, 20, 24, 28, 32) on the deep underslung cable cradle!!
    # Funicular y for 5 loads at 16,20,24,28,32 anchored at T0(0,0) and T12(48,0):
    # M(16) = 2.5*16 = 40, M(20) = 2.5*20 - 4 = 46, M(24) = 2.5*24 - 12 = 48
    m5 = {4: 40.0, 5: 46.0, 6: 48.0, 7: 46.0, 8: 40.0}
    for k in range(4, 9):
        x = 4.0 * k
        yb = round(-sag * (m5[k] / 48.0), 1)
        joints[f"B{k}"] = (x, yb)
        joints[f"U{k}"] = (x, round(yb / 3.0, 1))
        joints[f"V{k}"] = (x, round(2.0 * yb / 3.0, 1))
    # Total user joints = 4 + 5*3 = 19 joints!!

    edges = [
        # Left haunch truss (every compression segment <= 5.00m!)
        ("L2", "AL1", "rigid"),
        ("AL1", "AL2", "rigid"),
        ("AL2", "T3", "rigid"),
        ("T1", "AL1", "rigid"),
        ("T2", "AL2", "rigid"),
        ("L1", "AL1", "opt"),
        ("T0", "AL1", "cable_opt"),
        ("T1", "AL2", "cable_opt"),
        ("AL1", "T2", "opt"),

        # Right haunch truss
        ("R2", "AR1", "rigid"),
        ("AR1", "AR2", "rigid"),
        ("AR2", "T9", "rigid"),
        ("T11", "AR1", "rigid"),
        ("T10", "AR2", "rigid"),
        ("R1", "AR1", "opt"),
        ("T12", "AR1", "cable_opt"),
        ("T11", "AR2", "cable_opt"),
        ("AR1", "T10", "opt"),
    ]

    # Main underslung cable T0 -> B4 -> B5 -> B6 -> B7 -> B8 -> T12
    # Check T0(0,0) -> B4(16, -10.0): L = sqrt(256 + 100) = 18.87m <= 30m!
    edges.append(("T0", "B4", "cable_only"))
    for k in range(4, 8):
        edges.append((f"B{k}", f"B{k+1}", "cable_only"))
    edges.append(("B8", "T12", "cable_only"))

    # Direct radial stays from T0 and T12 to B5, B6, B7 (all <= 29.9m!)
    for k in [5, 6, 7]:
        yb = joints[f"B{k}"][1]
        if math.hypot(4.0 * k, yb) <= 29.95:
            edges.append(("T0", f"B{k}", "cable_opt"))
        if math.hypot(48.0 - 4.0 * k, yb) <= 29.95:
            edges.append(("T12", f"B{k}", "cable_opt"))

    # 3-tier verticals for T4..T8
    for k in range(4, 9):
        edges.append((f"T{k}", f"U{k}", "rigid"))
        edges.append((f"U{k}", f"V{k}", "rigid"))
        edges.append((f"V{k}", f"B{k}", "rigid"))

    # Local bracing of U4..U8 and V4..V8
    for k in range(4, 8):
        edges.append((f"U{k}", f"U{k+1}", "rigid"))
        edges.append((f"V{k}", f"V{k+1}", "rigid"))
    edges.append(("T4", "U5", "rigid"))
    edges.append(("T8", "U7", "rigid"))
    edges.append(("B4", "V5", "rigid"))
    edges.append(("B8", "V7", "rigid"))

    # Optional stiffening diagonals in the 4 central panels
    for k in range(4, 8):
        edges.append((f"T{k}", f"B{k+1}", "cable_opt"))
        edges.append((f"T{k+1}", f"B{k}", "cable_opt"))

    return joints, edges


def build_rigid_web_arch(crown_y=12.0):
    """Through-Arch where verticals are WOOD/STEEL ('any'/'rigid') so arch nodes NEVER go slack/loose!"""
    joints = {}
    xs = [2.0, 4.0, 6.0, 8.0, 12.0, 16.0, 20.0, 24.0, 28.0, 32.0, 36.0, 40.0, 42.0, 44.0, 46.0]
    rise = crown_y + 8.0
    a_names = []
    for i, x in enumerate(xs, 1):
        u = (x - 24.0) / 24.0
        y = round(crown_y - rise * u * u, 1)
        if abs(y) < 0.8 and x in [4.0, 8.0, 40.0, 44.0]:
            y = 1.2 if y >= 0 else -1.2
        name = f"A{i}"
        joints[name] = (x, y)
        a_names.append((name, x, y))

    edges = []
    prev = "L2"
    for name, x, y in a_names:
        edges.append((prev, name, "rigid"))
        prev = name
    edges.append((prev, "R2", "rigid"))

    x_to_a = {x: name for name, x, y in a_names}
    edges += [
        (x_to_a[2.0], "L1", "rigid"), (x_to_a[2.0], "T1", "rigid"),
        (x_to_a[6.0], "T1", "rigid"), (x_to_a[6.0], "T2", "rigid"),
        (x_to_a[46.0], "R1", "rigid"), (x_to_a[46.0], "T11", "rigid"),
        (x_to_a[42.0], "T11", "rigid"), (x_to_a[42.0], "T10", "rigid"),
    ]
    for k in range(1, 12):
        x = 4.0 * k
        edges.append((x_to_a[x], f"T{k}", "rigid"))
    for k in range(2, 10):
        x1, x2 = 4.0 * k, 4.0 * (k + 1)
        edges.append((x_to_a[x1], f"T{k+1}", "cable_opt"))
        edges.append((x_to_a[x2], f"T{k}", "cable_opt"))
    return joints, edges


best_all = (0, None, None)
for label, fn in [
    ("Cradle_V2_Rad_X", lambda: build_cradle_v2(12.0, True, True)),
    ("Cradle_V2_Rad_NoX", lambda: build_cradle_v2(11.6, False, True)),
    ("Cradle_V2_NoRad_X", lambda: build_cradle_v2(12.0, True, False)),
    ("Haunch5_Underslung_12", lambda: build_full_span_underslung_v2(12.0)),
    ("Haunch5_Underslung_11.5", lambda: build_full_span_underslung_v2(11.5)),
    ("Rigid_Arch_11.5", lambda: build_rigid_web_arch(11.5)),
]:
    j, e = fn()
    best = None
    for W in range(250, 950, 15):
        d = fsd_size_skeleton(j, e, W, n_iters=9, safety=1.015)
        if d is None:
            continue
        r, _ = eval_design(d, fast=True)
        if r.valid and (best is None or r.score > best[0]):
            best = (r.score, W, d, r)
    if best:
        sc, Wt, d, r = best
        rf, brk = eval_design(d, fast=False)
        print(
            f"{label:24s}: target={Wt} -> FULL={rf.score} t (fast={sc}), cost={rf.cost:.1f}, "
            f"joints={len(d['joints'])}, beams={len(d['beams'])}, disp={rf.max_disp_at_pass:.3f}m, fail={rf.fail_mode}"
        )
        if rf.score > best_all[0]:
            best_all = (rf.score, label, d)
    else:
        print(f"{label:24s}: none <800")

if best_all[0] > 332:
    save_design(best_all[2], "bridge.json")
    print(f"\nNEW BEST SAVED: {best_all[1]} -> {best_all[0]} t!")
