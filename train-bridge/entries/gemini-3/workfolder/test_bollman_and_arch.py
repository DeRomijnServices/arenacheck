import math
from bridge_lib import FIXED_COORDS, eval_design, inspect_design, save_design
from explore import best_bundle_for_edge, fsd_size_skeleton


def build_direct_underslung(y6=12.0, y5=9.8, y4=8.8, y3=7.2):
    """
    Zero-X-diagonal Direct-Stay Underslung Bridge:
    - T1, T2 supported directly from L2(0,-8) via braced struts (completely isolated from central cable!)
    - T10, T11 supported directly from R2(48,-8) via braced struts
    - T3..T9 supported by verticals down to B3..B9
    - B6(24, -y6), B5(20, -y5), B7(28, -y5) connected by DIRECT straight cables to BOTH T0(0,0) and T12(48,0)!
    - Plus parabolic bottom cable T0 - B3 - B4 - B5 - B6 - B7 - B8 - B9 - T12!
    - Vertical struts T_k..B_k split into segments <= 4.0m (wood/steel 100% buckling efficiency!),
      horizontally braced straight to L1(0,-4)/R1(48,-4) and L2(0,-8)/R2(48,-8) with light wood ties!
    """
    joints = {}
    # Independent side struts for T1, T2 and T10, T11:
    joints["SL1"] = (2.0, -4.0)
    joints["SL2"] = (4.0, -4.0)
    joints["SR1"] = (46.0, -4.0)
    joints["SR2"] = (44.0, -4.0)

    ys = {3: -y3, 4: -y4, 5: -y5, 6: -y6, 7: -y5, 8: -y4, 9: -y3}
    has_2tier = {}
    for k in range(3, 10):
        x = 4.0 * k
        yb = round(ys[k], 1)
        joints[f"B{k}"] = (x, yb)
        if abs(yb) > 9.6:
            # 3 segments (2 intermediate nodes) so each segment <= 4.0m
            joints[f"U{k}"] = (x, round(yb / 3.0, 1))
            joints[f"V{k}"] = (x, round(2.0 * yb / 3.0, 1))
            has_2tier[k] = 2
        else:
            # 2 segments (1 intermediate node) <= 4.8m! (<= 5.0m -> wood gets FULL 40t, steel FULL 200t!)
            joints[f"U{k}"] = (x, round(0.5 * yb, 1))
            has_2tier[k] = 1

    edges = [
        # Left side independent struts for T1, T2
        ("L2", "SL1", "rigid"), ("SL1", "T1", "rigid"), ("L1", "SL1", "rigid"),
        ("L2", "SL2", "rigid"), ("SL2", "T2", "rigid"), ("SL1", "SL2", "rigid"),
        # Right side independent struts for T10, T11
        ("R2", "SR1", "rigid"), ("SR1", "T11", "rigid"), ("R1", "SR1", "rigid"),
        ("R2", "SR2", "rigid"), ("SR2", "T10", "rigid"), ("SR1", "SR2", "rigid"),
    ]

    # Parabolic bottom cable T0 - B3 - B4 - B5 - B6 - B7 - B8 - B9 - T12
    edges.append(("T0", "B3", "cable_only"))
    for k in range(3, 9):
        edges.append((f"B{k}", f"B{k+1}", "cable_only"))
    edges.append(("B9", "T12", "cable_only"))

    # Direct radial stays from T0 and T12 (all < 30m!)
    for k in [4, 5, 6, 7]:
        if math.hypot(4.0 * k, ys[k]) <= 29.95:
            edges.append(("T0", f"B{k}", "cable_opt"))
        if math.hypot(48.0 - 4.0 * k, ys[k]) <= 29.95:
            edges.append(("T12", f"B{k}", "cable_opt"))

    # Vertical struts T_k -> ... -> B_k
    for k in range(3, 10):
        if has_2tier[k] == 2:
            edges.append((f"T{k}", f"U{k}", "rigid"))
            edges.append((f"U{k}", f"V{k}", "rigid"))
            edges.append((f"V{k}", f"B{k}", "rigid"))
        else:
            edges.append((f"T{k}", f"U{k}", "rigid"))
            edges.append((f"U{k}", f"B{k}", "rigid"))

    # Light horizontal bracing of U (and V) directly to L1 / R1 (NOT SL2/SR2!)
    edges.append(("L1", "U3", "rigid"))
    for k in range(3, 9):
        edges.append((f"U{k}", f"U{k+1}", "rigid"))
    edges.append(("U9", "R1", "rigid"))

    v_keys = [k for k in range(3, 10) if has_2tier[k] == 2]
    if v_keys:
        edges.append((f"B{v_keys[0]-1}", f"V{v_keys[0]}", "rigid"))
        for i in range(len(v_keys) - 1):
            edges.append((f"V{v_keys[i]}", f"V{v_keys[i+1]}", "rigid"))
        edges.append((f"V{v_keys[-1]}", f"B{v_keys[-1]+1}", "rigid"))

    return joints, edges


def build_clean_arch(crown_y=12.8):
    """
    Clean 12-panel Through-Arch aligned directly with x = 4, 8, 12, ..., 44 (11 arch joints A1..A11)!
    Wait: check segment lengths at dx = 4.0m!
    y(x) = crown_y - (crown_y + 8) * ((x - 24)/24)^2.
    For crown_y = 10.0 (rise = 18.0m):
    At x=0 -> 4: dy = 18*(1 - (20/24)^2) = 18*(11/36) = 5.5m, dx = 4.0m -> L = sqrt(16+30.25) = 6.80m!
    What if we add JUST ONE mid-joint on the two steepest end panels (0->2->4 and 44->46->48):
    0->2: dx=2, dy=2.87 -> L=3.50m! 2->4: dx=2, dy=2.62 -> L=3.30m!
    4->8: dx=4, dy=18*((20/24)^2 - (16/24)^2) = 18*(144/576) = 4.50m -> L = sqrt(16+20.25) = 6.02m (or crown_y=8.5 -> L=5.47m!).
    Even better: 15 equal-arclength arch nodes A1..A14 PLUS ONLY ONE VERTICAL HANGER per T2..T10 (9 vertical hangers!)
    plus light arch-to-track cable triangulation!
    Wait: why did Through_Arch fail earlier? Let's check error_code!
    """
    joints = {}
    # Put arch joints directly ABOVE/BELOW T1..T11 at x = 4, 8, ..., 44, PLUS mid-arch joints at x=2, 6, 42, 46 so ALL arch segments <= 5.2m!
    xs = [2.0, 4.0, 6.0, 8.0, 12.0, 16.0, 20.0, 24.0, 28.0, 32.0, 36.0, 40.0, 42.0, 44.0, 46.0]
    rise = crown_y + 8.0
    a_names = []
    for i, x in enumerate(xs, 1):
        u = (x - 24.0) / 24.0
        y = round(crown_y - rise * u * u, 1)
        if abs(y) < 0.6 and x in [4.0, 8.0, 40.0, 44.0]:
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

    # Brace mid-joints (x=2, 6, 42, 46) to nearest wall / track joint
    x_to_a = {x: name for name, x, y in a_names}
    edges.append((x_to_a[2.0], "L1", "rigid"))
    edges.append((x_to_a[2.0], "T1", "rigid"))
    edges.append((x_to_a[6.0], "T1", "rigid"))
    edges.append((x_to_a[6.0], "T2", "rigid"))
    edges.append((x_to_a[46.0], "R1", "rigid"))
    edges.append((x_to_a[46.0], "T11", "rigid"))
    edges.append((x_to_a[42.0], "T11", "rigid"))
    edges.append((x_to_a[42.0], "T10", "rigid"))

    # Vertical hangers / struts at x = 4, 8, ..., 44
    for k in range(1, 12):
        x = 4.0 * k
        an = x_to_a[x]
        ay = joints[an][1]
        if ay > 0.0:
            edges.append((an, f"T{k}", "cable_only"))
        else:
            edges.append((an, f"T{k}", "rigid"))

    # Light cable diagonals between arch joints (x=8..40) and adjacent track joints to prevent arch asymmetric buckling!
    for k in range(2, 10):
        x1, x2 = 4.0 * k, 4.0 * (k + 1)
        if joints[x_to_a[x1]][1] > 0:
            edges.append((x_to_a[x1], f"T{k+1}", "cable_opt"))
        if joints[x_to_a[x2]][1] > 0:
            edges.append((x_to_a[x2], f"T{k}", "cable_opt"))

    return joints, edges


for label, fn in [
    ("Direct_Underslung_12", lambda: build_direct_underslung(12.0, 9.8, 8.8, 7.2)),
    ("Direct_Underslung_9.8", lambda: build_direct_underslung(9.8, 9.4, 8.4, 6.8)),
    ("Clean_Arch_10.5", lambda: build_clean_arch(10.5)),
    ("Clean_Arch_13.0", lambda: build_clean_arch(13.0)),
]:
    j, e = fn()
    best = None
    for W in range(250, 900, 15):
        d = fsd_size_skeleton(j, e, W, n_iters=10, safety=1.015)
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
    else:
        # diagnose at W=200
        d = fsd_size_skeleton(j, e, 200, n_iters=8, safety=1.02)
        if d is None:
            print(f"{label:24s}: d=None even at W=200")
        else:
            r, _ = eval_design(d, fast=True)
            print(f"{label:24s}: at W=200 valid={r.valid} err={r.error_code} cost={r.cost:.1f} nbeams={len(d['beams'])}")
