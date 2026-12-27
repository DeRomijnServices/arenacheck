import math
import sim_py
from explore import auto_size_bridge


def build_sym_system(left_joints, center_joints, sym_edge_specs, center_edge_specs):
    """
    Helper to build strictly x-symmetric bridges around x = 24.0!
    left_joints: dict name -> (x, y) with x < 24
    center_joints: dict name -> (24.0, y)
    Automatically creates right mirror joints 'r_' + name at (48 - x, y).
    Mirror of predefined: T0<->T12, T1<->T11, ..., T6<->T6, L1<->R1, L2<->R2, LB<->RB.
    sym_edge_specs: list of (u, v, init_mats, allow_zero) where edge != its mirror
    center_edge_specs: list of (u, v, init_mats, allow_zero) where edge == its mirror (or crosses center symmetrically)
    """
    pre_mirror = {f"T{i}": f"T{12-i}" for i in range(13)}
    pre_mirror.update({"L1": "R1", "R1": "L1", "L2": "R2", "R2": "L2", "LB": "RB", "RB": "LB"})

    joints = {}
    mirror_map = dict(pre_mirror)
    for nm, (x, y) in left_joints.items():
        joints[nm] = (round(x, 1), round(y, 1))
        rnm = "r" + nm
        joints[rnm] = (round(48.0 - x, 1), round(y, 1))
        mirror_map[nm] = rnm
        mirror_map[rnm] = nm
    for nm, (x, y) in center_joints.items():
        joints[nm] = (24.0, round(y, 1))
        mirror_map[nm] = nm

    edges = []
    sym_groups = []
    for (u, v, mats, az) in sym_edge_specs:
        mu, mv = mirror_map[u], mirror_map[v]
        if (u == mu and v == mv) or (u == mv and v == mu):
            idx = len(edges)
            edges.append((u, v, mats, az))
            sym_groups.append([idx])
        else:
            i1 = len(edges)
            edges.append((u, v, mats, az))
            i2 = len(edges)
            edges.append((mu, mv, mats, az))
            sym_groups.append([i1, i2])

    for (u, v, mats, az) in center_edge_specs:
        idx = len(edges)
        edges.append((u, v, mats, az))
        sym_groups.append([idx])

    return joints, edges, sym_groups


# Archetype 1: Underslung parabolic tension cable + braced vertical posts + rock knees
def make_archetype_1(y_mid=-12.0):
    left_j = {
        "k1": (3.2, -4.8),
        # Mid-tier bracing joints
        "m2": (8.0, -4.0),
        "m3": (12.0, -4.2),
        "m4": (16.0, -4.2),
        "m5": (20.0, -4.2),
        # Lower-tier bracing joints
        "n3": (12.0, -7.2),
        "n4": (16.0, -8.0),
        "n5": (20.0, -8.2),
        # Cable curve joints
        "c2": (8.0, round(y_mid * (1.0 - ((8.0 - 24.0) / 24.0) ** 2) - 1.5, 1)),
        "c3": (12.0, round(y_mid * (1.0 - ((12.0 - 24.0) / 24.0) ** 2) - 0.8, 1)),
        "c4": (16.0, round(y_mid * (1.0 - ((16.0 - 24.0) / 24.0) ** 2) - 0.3, 1)),
        "c5": (20.0, round(y_mid * (1.0 - ((20.0 - 24.0) / 24.0) ** 2), 1)),
    }
    center_j = {
        "m6": (24.0, -4.2),
        "n6": (24.0, -8.2),
        "c6": (24.0, y_mid),
    }
    sym_e = [
        # Rock knee for T1 & T2
        ("L2", "k1", ["steel"], False),
        ("L1", "k1", ["wood"], False),
        ("k1", "T1", ["steel"], False),
        ("k1", "m2", ["wood"], False),
        ("L2", "c2", ["wood"], True),
        # Verticals at x=8,12,16,20
        ("T2", "m2", ["steel"], False),
        ("m2", "c2", ["steel"], False),
        ("T3", "m3", ["steel"], False),
        ("m3", "n3", ["steel"], False),
        ("n3", "c3", ["steel"], False),
        ("T4", "m4", ["steel"], False),
        ("m4", "n4", ["steel"], False),
        ("n4", "c4", ["steel"], False),
        ("T5", "m5", ["steel"], False),
        ("m5", "n5", ["steel"], False),
        ("n5", "c5", ["steel"], False),
        # Horizontal column bracing
        ("m2", "m3", ["wood"], False),
        ("m3", "m4", ["wood"], False),
        ("m4", "m5", ["wood"], False),
        ("m5", "m6", ["wood"], False),
        ("c2", "n3", ["wood"], False),
        ("n3", "n4", ["wood"], False),
        ("n4", "n5", ["wood"], False),
        ("n5", "n6", ["wood"], False),
        # Truss shear diagonals (top bay T - m, stiffening against asymmetric train load!)
        ("T1", "m2", ["wood"], True),
        ("T2", "m3", ["wood"], True),
        ("m2", "T3", ["cable"], True),
        ("T3", "m4", ["wood"], True),
        ("m3", "T4", ["cable"], True),
        ("T4", "m5", ["wood"], True),
        ("m4", "T5", ["cable"], True),
        ("T5", "m6", ["wood"], True),
        ("m5", "T6", ["cable"], True),
        # Main bottom parabolic tension cable!
        ("T0", "c2", ["cable", "cable", "cable"], False),
        ("T1", "c2", ["cable"], True), # harvests free T0-T1 tension!
        ("c2", "c3", ["cable", "cable", "cable"], False),
        ("c3", "c4", ["cable", "cable", "cable"], False),
        ("c4", "c5", ["cable", "cable", "cable"], False),
        ("c5", "c6", ["cable", "cable", "cable"], False),
        # Optional direct radial cables from T0!
        ("T0", "c3", ["cable"], True),
        ("T0", "c4", ["cable"], True),
        ("T0", "c5", ["cable"], True),
        ("T0", "c6", ["cable"], True),
    ]
    center_e = [
        ("T6", "m6", ["steel"], False),
        ("m6", "n6", ["steel"], False),
        ("n6", "c6", ["steel"], False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


# Archetype 2: Through Parabolic Arch from L2/R2 rising to y_crown = +12
def make_archetype_2(y_crown=12.0):
    h = y_crown + 8.0
    def y_arch(x):
        return round(-8.0 + h * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    # Split steep ends at x=2, 4, 6.5, 9.5, 13, 16.5, 20.2, 24 so every arch chord <= 4.9m!
    left_j = {
        "a1": (2.2, y_arch(2.2)),
        "a2": (4.5, y_arch(4.5)),
        "a3": (8.0, y_arch(8.0)),
        "a4": (12.0, y_arch(12.0)),
        "a5": (16.0, y_arch(16.0)),
        "a6": (20.0, y_arch(20.0)),
    }
    center_j = {
        "a7": (24.0, y_crown),
    }
    sym_e = [
        # Arch rib
        ("L2", "a1", ["steel"], False),
        ("a1", "a2", ["steel"], False),
        ("a2", "a3", ["steel"], False),
        ("a3", "a4", ["steel"], False),
        ("a4", "a5", ["steel"], False),
        ("a5", "a6", ["steel"], False),
        ("a6", "a7", ["steel"], False),
        # Bracing near wall
        ("L1", "a1", ["wood"], False),
        ("L1", "a2", ["wood"], False),
        ("T0", "a2", ["wood"], True),
        ("a2", "T1", ["steel"], False),
        # Verticals & diagonals to track T1..T6
        ("a3", "T2", ["cable"], False),
        ("a4", "T3", ["cable"], False),
        ("a5", "T4", ["cable"], False),
        ("a6", "T5", ["cable"], False),
        # Stiffening diagonals between arch and free track!
        ("T1", "a3", ["wood"], False),
        ("a2", "T2", ["wood"], True),
        ("T2", "a4", ["cable"], True),
        ("a3", "T3", ["cable"], True),
        ("T3", "a5", ["cable"], True),
        ("a4", "T4", ["cable"], True),
        ("T4", "a6", ["cable"], True),
        ("a5", "T5", ["cable"], True),
        ("T5", "a7", ["cable"], True),
        ("a6", "T6", ["cable"], True),
    ]
    center_e = [
        ("a7", "T6", ["cable"], False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


# Archetype 3: Underslung Spandrel-Braced Arch below deck from L2/R2 (-8 -> -2.2)
def make_archetype_3(y_crown=-2.2):
    h = y_crown + 8.0
    def y_arch(x):
        return round(-8.0 + h * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    left_j = {
        "a1": (4.0, y_arch(4.0)),
        "a2": (8.0, y_arch(8.0)),
        "a3": (12.0, y_arch(12.0)),
        "a4": (16.0, y_arch(16.0)),
        "a5": (20.0, y_arch(20.0)),
    }
    center_j = {
        "a6": (24.0, y_crown),
    }
    sym_e = [
        ("L2", "a1", ["steel"], False),
        ("a1", "a2", ["steel"], False),
        ("a2", "a3", ["steel"], False),
        ("a3", "a4", ["steel"], False),
        ("a4", "a5", ["steel"], False),
        ("a5", "a6", ["steel"], False),
        ("L1", "a1", ["wood"], False),
        ("a1", "T1", ["steel"], False),
        ("a2", "T2", ["steel"], False),
        ("a3", "T3", ["steel"], False),
        ("a4", "T4", ["steel"], False),
        ("a5", "T5", ["steel"], False),
        # Web diagonals
        ("T0", "a1", ["cable"], True),
        ("T1", "a2", ["cable"], False),
        ("a1", "T2", ["wood"], True),
        ("T2", "a3", ["cable"], False),
        ("a2", "T3", ["wood"], True),
        ("T3", "a4", ["cable"], False),
        ("a3", "T4", ["wood"], True),
        ("T4", "a5", ["cable"], False),
        ("a4", "T5", ["wood"], True),
        ("T5", "a6", ["cable"], False),
        ("a5", "T6", ["wood"], True),
    ]
    center_e = [
        ("a6", "T6", ["steel"], False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


# Archetype 4: Hybrid Underslung Arch (L2/R2 -> -2.8) + Underslung Tension Cable (T0/T12 -> -12.0)!
def make_archetype_4():
    # Arch nodes at y ~ -6.7 .. -3.5 serve BOTH as a compression arch from L2/R2 AND as mid-tier bracing for posts down to -12.0!
    left_j = {
        "k1": (3.2, -4.8),
        "a2": (8.0, -4.2),
        "a3": (12.0, -3.8),
        "a4": (16.0, -3.8),
        "a5": (20.0, -3.8),
        "n3": (12.0, -7.2),
        "n4": (16.0, -7.8),
        "n5": (20.0, -8.0),
        "c2": (8.0, -8.0),
        "c3": (12.0, -10.2),
        "c4": (16.0, -11.4),
        "c5": (20.0, -11.9),
    }
    center_j = {
        "a6": (24.0, -3.8),
        "n6": (24.0, -8.0),
        "c6": (24.0, -12.0),
    }
    sym_e = [
        # Upper arch / knee from L2 & L1
        ("L2", "k1", ["steel"], False),
        ("L1", "k1", ["wood"], False),
        ("k1", "T1", ["steel"], False),
        ("k1", "a2", ["steel"], False),
        ("a2", "a3", ["steel"], False),
        ("a3", "a4", ["steel"], False),
        ("a4", "a5", ["steel"], False),
        ("a5", "a6", ["steel"], False),
        # Verticals T -> a -> n -> c
        ("T2", "a2", ["steel"], False),
        ("a2", "c2", ["steel"], False),
        ("T3", "a3", ["steel"], False),
        ("a3", "n3", ["steel"], False),
        ("n3", "c3", ["steel"], False),
        ("T4", "a4", ["steel"], False),
        ("a4", "n4", ["steel"], False),
        ("n4", "c4", ["steel"], False),
        ("T5", "a5", ["steel"], False),
        ("a5", "n5", ["steel"], False),
        ("n5", "c5", ["steel"], False),
        # Lower horizontal column bracing
        ("L2", "c2", ["wood"], True),
        ("c2", "n3", ["wood"], False),
        ("n3", "n4", ["wood"], False),
        ("n4", "n5", ["wood"], False),
        ("n5", "n6", ["wood"], False),
        # Stiffening diagonals in top bay (T <-> a)
        ("T1", "a2", ["cable"], True),
        ("k1", "T2", ["wood"], True),
        ("T2", "a3", ["cable"], True),
        ("a2", "T3", ["wood"], True),
        ("T3", "a4", ["cable"], True),
        ("a3", "T4", ["wood"], True),
        ("T4", "a5", ["cable"], True),
        ("a4", "T5", ["wood"], True),
        ("T5", "a6", ["cable"], True),
        ("a5", "T6", ["wood"], True),
        # Main bottom parabolic cable + radial fans
        ("T0", "c2", ["cable", "cable"], False),
        ("T1", "c2", ["cable"], True),
        ("c2", "c3", ["cable", "cable"], False),
        ("c3", "c4", ["cable", "cable"], False),
        ("c4", "c5", ["cable", "cable"], False),
        ("c5", "c6", ["cable", "cable"], False),
        ("T0", "c3", ["cable"], True),
        ("T0", "c4", ["cable"], True),
        ("T0", "c5", ["cable"], True),
        ("T0", "c6", ["cable"], True),
    ]
    center_e = [
        ("T6", "a6", ["steel"], False),
        ("a6", "n6", ["steel"], False),
        ("n6", "c6", ["steel"], False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


# Archetype 5: Cable-stayed tower + Rock knees
def make_archetype_5():
    # Braced A-frame / portal tower up to (0, 16) anchored to LB(-12, 0), T0(0,0), plus L1/L2 knees for T1, T2
    left_j = {
        "k1": (3.2, -4.8),
        "k2": (6.5, -3.5),
        "p1": (0.0, 4.5),
        "p2": (0.0, 9.0),
        "p3": (0.0, 13.5),
        "p4": (0.0, 16.0),
        "b1": (-3.5, 4.5),
        "b2": (-3.5, 9.0),
        "b3": (-2.5, 13.5),
    }
    center_j = {}
    sym_e = [
        # Rock knees for T1, T2
        ("L2", "k1", ["steel"], False),
        ("L1", "k1", ["wood"], False),
        ("k1", "T1", ["steel"], False),
        ("k1", "k2", ["steel"], False),
        ("k2", "T2", ["steel"], False),
        ("T1", "k2", ["wood"], False),
        # Braced tower
        ("T0", "p1", ["steel"], False),
        ("p1", "p2", ["steel"], False),
        ("p2", "p3", ["steel"], False),
        ("p3", "p4", ["steel"], False),
        ("T0", "b1", ["wood"], False),
        ("LB", "b1", ["wood"], True),
        ("b1", "p1", ["wood"], False),
        ("b1", "p2", ["wood"], False),
        ("b1", "b2", ["wood"], False),
        ("b2", "p2", ["wood"], False),
        ("b2", "p3", ["wood"], False),
        ("b2", "b3", ["wood"], False),
        ("b3", "p3", ["wood"], False),
        ("b3", "p4", ["wood"], False),
        # Backstays
        ("LB", "p4", ["cable", "cable"], False),
        ("LB", "p3", ["cable"], True),
        # Forestays to T3, T4, T5, T6
        ("p4", "T3", ["cable"], False),
        ("p4", "T4", ["cable"], False),
        ("p4", "T5", ["cable"], False),
        ("p4", "T6", ["cable"], False),
        ("p3", "T2", ["cable"], True),
        ("p3", "T3", ["cable"], True),
        ("p3", "T4", ["cable"], True),
    ]
    return build_sym_system(left_j, center_j, sym_e, [])


if __name__ == "__main__":
    best_overall = (-1, None, "")
    for name, fn in [
        ("A1_underslung_cable_-12", lambda: make_archetype_1(-12.0)),
        ("A2_through_arch_+12", lambda: make_archetype_2(12.0)),
        ("A2_through_arch_+9", lambda: make_archetype_2(9.0)),
        ("A3_underslung_arch_-2.2", lambda: make_archetype_3(-2.2)),
        ("A3_underslung_arch_-3.5", lambda: make_archetype_3(-3.5)),
        ("A4_hybrid_arch_cable", make_archetype_4),
        ("A5_cable_stayed_knees", make_archetype_5),
    ]:
        j, e, sg = fn()
        des, sc = auto_size_bridge(j, e, sg)
        if des is None:
            print(f"{name}: INVALID -> {sc}")
        else:
            ev = sim_py.evaluate_design(des, exact=True)
            print(f"{name:26s} | exact_score={ev['score']:4d} t | cost={ev['cost']:6.2f} | joints={len(des['joints']):2d} | beams={len(des['beams']):3d} | reason={ev['reason']} | broken={ev['broken'][:5]}")
            if ev["score"] > best_overall[0]:
                best_overall = (ev["score"], des, name)

    if best_overall[1] is not None:
        sim_py.save_design(best_overall[1], "bridge.json")
        print(f"\nSaved best initial bridge ({best_overall[2]}, {best_overall[0]} t) to bridge.json!")
