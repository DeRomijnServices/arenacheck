import math
import sim_py
from test_archetypes import build_sym_system
from sizer_v2 import size_from_minimal


def add_track_reinforcement(sym_e):
    for i in range(6):
        sym_e.append((f"T{i}", f"T{i+1}", "track", True))


def gen_underslung_cable(y_mid=-12.0, use_fink_rays=True):
    # T1 supported directly by rock knee k1(3.2, -4.8) from L2 & L1!
    # T2..T10 supported by underslung parabolic cable from T0 & T1!
    def yc(x):
        # Parabola passing through (0, 0) and (24, y_mid) -> y_mid * (1 - ((x-24)/24)^2)
        return round(y_mid * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    left_j = {
        "k1": (3.2, -4.8),
        "m2": (8.0, -3.5),
        "m3": (12.0, -4.2),
        "m4": (16.0, -4.2),
        "m5": (20.0, -4.2),
        "n3": (12.0, -6.8),
        "n4": (16.0, -7.6),
        "n5": (20.0, -8.0),
        "c2": (8.0, min(-6.5, yc(8.0))),
        "c3": (12.0, min(-9.2, yc(12.0))),
        "c4": (16.0, min(-10.8, yc(16.0))),
        "c5": (20.0, min(-11.7, yc(20.0))),
    }
    center_j = {
        "m6": (24.0, -4.2),
        "n6": (24.0, -8.0),
        "c6": (24.0, y_mid),
    }
    sym_e = [
        # Knee for T1
        ("L2", "k1", "comp", False),
        ("L1", "k1", "comp", False),
        ("k1", "T1", "comp", False),
        ("T0", "k1", "cable", True),
        # Verticals at T2..T5
        ("T2", "m2", "comp", False),
        ("m2", "c2", "comp", False),
        ("T3", "m3", "comp", False),
        ("m3", "n3", "comp", False),
        ("n3", "c3", "comp", False),
        ("T4", "m4", "comp", False),
        ("m4", "n4", "comp", False),
        ("n4", "c4", "comp", False),
        ("T5", "m5", "comp", False),
        ("m5", "n5", "comp", False),
        ("n5", "c5", "comp", False),
        # Column lateral bracing tiers
        ("k1", "m2", "comp", False),
        ("m2", "m3", "comp", False),
        ("m3", "m4", "comp", False),
        ("m4", "m5", "comp", False),
        ("m5", "m6", "comp", False),
        ("c2", "n3", "comp", False),
        ("n3", "n4", "comp", False),
        ("n4", "n5", "comp", False),
        ("n5", "n6", "comp", False),
        # X-bracing diagonals in top stiffening truss bay (T <-> m)
        ("T1", "m2", "any", False),
        ("k1", "T2", "comp", True),
        ("T2", "m3", "any", False),
        ("m2", "T3", "any", False),
        ("T3", "m4", "any", False),
        ("m3", "T4", "any", False),
        ("T4", "m5", "any", False),
        ("m4", "T5", "any", False),
        ("T5", "m6", "any", False),
        ("m5", "T6", "any", False),
        # Main bottom parabolic cable chain!
        ("T0", "c2", "cable", False),
        ("T1", "c2", "cable", True),
        ("c2", "c3", "cable", False),
        ("c3", "c4", "cable", False),
        ("c4", "c5", "cable", False),
        ("c5", "c6", "cable", False),
    ]
    if use_fink_rays:
        sym_e.extend([
            ("T0", "c3", "cable", True),
            ("T0", "c4", "cable", True),
            ("T0", "c5", "cable", True),
            ("T0", "c6", "cable", True),
            ("T1", "c3", "cable", True),
            ("T1", "c4", "cable", True),
        ])
    add_track_reinforcement(sym_e)
    center_e = [
        ("T6", "m6", "comp", False),
        ("m6", "n6", "comp", False),
        ("n6", "c6", "comp", False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def gen_underslung_arch(y_crown=-3.2):
    # Parabolic compression arch below deck from L2/R2 (-8) to (24, y_crown)
    # Every segment <= 4.6m! Split first panel (0,-8)->(4, y(4)) if > 4.8m!
    h = y_crown + 8.0
    def ya(x):
        return round(-8.0 + h * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    left_j = {
        "a1": (4.0, ya(4.0)),
        "a2": (8.0, ya(8.0)),
        "a3": (12.0, ya(12.0)),
        "a4": (16.0, ya(16.0)),
        "a5": (20.0, ya(20.0)),
    }
    center_j = {
        "a6": (24.0, round(y_crown, 1)),
    }
    sym_e = [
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
        # Full X-diagonals between arch and track!
        ("T0", "a1", "any", False),
        ("T1", "a2", "any", False),
        ("a1", "T2", "any", False),
        ("T2", "a3", "any", False),
        ("a2", "T3", "any", False),
        ("T3", "a4", "any", False),
        ("a3", "T4", "any", False),
        ("T4", "a5", "any", False),
        ("a4", "T5", "any", False),
        ("T5", "a6", "any", False),
        ("a5", "T6", "any", False),
    ]
    add_track_reinforcement(sym_e)
    center_e = [
        ("a6", "T6", "comp", False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def gen_through_arch(y_crown=9.0):
    # Fine-segmented parabolic arch from L2/R2 (-8) to (24, y_crown) so ALL arch segments <= 4.7m!
    h = y_crown + 8.0
    def ya(x):
        return round(-8.0 + h * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    xs = [2.0, 4.0, 6.2, 8.8, 12.0, 16.0, 20.0]
    left_j = {f"a{i+1}": (x, ya(x)) for i, x in enumerate(xs)}
    center_j = {"a8": (24.0, round(y_crown, 1))}

    sym_e = [
        ("L2", "a1", "comp", False),
        ("a1", "a2", "comp", False),
        ("a2", "a3", "comp", False),
        ("a3", "a4", "comp", False),
        ("a4", "a5", "comp", False),
        ("a5", "a6", "comp", False),
        ("a6", "a7", "comp", False),
        ("a7", "a8", "comp", False),
        # Wall & deck bracing for steep lower arch ribs a1..a4
        ("L1", "a1", "comp", False),
        ("L1", "a2", "comp", False),
        ("T0", "a2", "any", False),
        ("T0", "a3", "any", True),
        ("a2", "T1", "comp", False),
        ("a3", "T1", "any", False),
        ("a3", "T2", "any", False),
        ("a4", "T2", "any", False),
        ("a4", "T3", "any", True),
        # Hangers & X-stays for upper arch a5(12), a6(16), a7(20), a8(24)
        ("a5", "T3", "cable", False),
        ("a6", "T4", "cable", False),
        ("a7", "T5", "cable", False),
        ("a5", "T2", "any", True),
        ("a5", "T4", "cable", False),
        ("a6", "T3", "cable", False),
        ("a6", "T5", "cable", False),
        ("a7", "T4", "cable", False),
        ("a7", "T6", "cable", False),
        ("a8", "T5", "cable", False),
    ]
    add_track_reinforcement(sym_e)
    center_e = [
        ("a8", "T6", "cable", False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


def gen_double_subdeck_hybrid(y_arch=-3.6, y_cab=-12.0):
    # Combines Underslung Spandrel Arch from L2/R2 (y=-8 -> y_arch) WITH Underslung Cable from T0/T12 (y=0 -> y_cab)!
    ha = y_arch + 8.0
    def ya(x):
        return round(-8.0 + ha * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)
    def yc(x):
        return round(y_cab * (1.0 - ((x - 24.0) / 24.0) ** 2), 1)

    left_j = {
        "a1": (4.0, ya(4.0)),
        "a2": (8.0, ya(8.0)),
        "a3": (12.0, ya(12.0)),
        "a4": (16.0, ya(16.0)),
        "a5": (20.0, ya(20.0)),
        "n4": (16.0, round(0.5 * (ya(16.0) + yc(16.0)), 1)),
        "n5": (20.0, round(0.5 * (ya(20.0) + yc(20.0)), 1)),
        "c2": (8.0, min(ya(8.0) - 2.5, yc(8.0))),
        "c3": (12.0, yc(12.0)),
        "c4": (16.0, yc(16.0)),
        "c5": (20.0, yc(20.0)),
    }
    center_j = {
        "a6": (24.0, round(y_arch, 1)),
        "n6": (24.0, round(0.5 * (y_arch + y_cab), 1)),
        "c6": (24.0, round(y_cab, 1)),
    }
    sym_e = [
        # Arch rib
        ("L2", "a1", "comp", False),
        ("a1", "a2", "comp", False),
        ("a2", "a3", "comp", False),
        ("a3", "a4", "comp", False),
        ("a4", "a5", "comp", False),
        ("a5", "a6", "comp", False),
        ("L1", "a1", "comp", False),
        # Upper verticals (Arch <-> Track)
        ("a1", "T1", "comp", False),
        ("a2", "T2", "comp", False),
        ("a3", "T3", "comp", False),
        ("a4", "T4", "comp", False),
        ("a5", "T5", "comp", False),
        # Upper diagonals (Arch <-> Track)
        ("T0", "a1", "any", False),
        ("T1", "a2", "any", False),
        ("a1", "T2", "any", False),
        ("T2", "a3", "any", False),
        ("a2", "T3", "any", False),
        ("T3", "a4", "any", False),
        ("a3", "T4", "any", False),
        ("T4", "a5", "any", False),
        ("a4", "T5", "any", False),
        ("T5", "a6", "any", False),
        ("a5", "T6", "any", False),
        # Lower verticals (Cable -> Arch!)
        ("a2", "c2", "comp", False),
        ("a3", "c3", "comp", False),
        ("a4", "n4", "comp", False),
        ("n4", "c4", "comp", False),
        ("a5", "n5", "comp", False),
        ("n5", "c5", "comp", False),
        # Bracing for n4, n5, n6
        ("c3", "n4", "comp", False),
        ("n4", "n5", "comp", False),
        ("n5", "n6", "comp", False),
        # Bottom parabolic tension cable!
        ("T0", "c2", "cable", False),
        ("T1", "c2", "cable", True),
        ("c2", "c3", "cable", False),
        ("c3", "c4", "cable", False),
        ("c4", "c5", "cable", False),
        ("c5", "c6", "cable", False),
        ("T0", "c3", "cable", True),
        ("T0", "c4", "cable", True),
        ("T0", "c5", "cable", True),
        ("T0", "c6", "cable", True),
    ]
    add_track_reinforcement(sym_e)
    center_e = [
        ("a6", "T6", "comp", False),
        ("a6", "n6", "comp", False),
        ("n6", "c6", "comp", False),
    ]
    return build_sym_system(left_j, center_j, sym_e, center_e)


if __name__ == "__main__":
    configs = [
        ("U_cable_-12_fink", lambda: gen_underslung_cable(-12.0, True)),
        ("U_cable_-12_pure", lambda: gen_underslung_cable(-12.0, False)),
        ("U_arch_-2.5", lambda: gen_underslung_arch(-2.5)),
        ("U_arch_-3.5", lambda: gen_underslung_arch(-3.5)),
        ("U_arch_-4.5", lambda: gen_underslung_arch(-4.5)),
        ("Through_arch_+8", lambda: gen_through_arch(8.0)),
        ("Through_arch_+10", lambda: gen_through_arch(10.0)),
        ("Through_arch_+12", lambda: gen_through_arch(12.0)),
        ("Double_hybrid_-3.5_-12", lambda: gen_double_subdeck_hybrid(-3.5, -12.0)),
        ("Double_hybrid_-4.2_-12", lambda: gen_double_subdeck_hybrid(-4.2, -12.0)),
    ]
    best = (325, None, "")
    for nm, fn in configs:
        j, e, sg = fn()
        des, sc = size_from_minimal(j, e, sg)
        if des is None:
            print(f"{nm:24s} | INVALID: {sc}")
            continue
        ev = sim_py.evaluate_design(des, exact=True)
        print(f"{nm:24s} | score={ev['score']:4d} t | cost={ev['cost']:6.2f} | joints={len(des['joints']):2d} | beams={len(des['beams']):3d} | reason={ev['reason']} | brk={ev['broken'][:4]}")
        if ev["score"] > best[0]:
            best = (ev["score"], des, nm)

    if best[1] is not None:
        sim_py.save_design(best[1], "bridge.json")
        print(f"\n>>> NEW BEST SAVED: {best[2]} -> {best[0]} t!")
