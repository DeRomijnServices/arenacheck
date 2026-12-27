import json
import time
import random
import sim_py
from test_archetypes import build_sym_system
from sizer_v2 import size_from_minimal
from fast_search import polish_discrete_beams


def gen_deep_split_arch(y1=-6.8, y2=-5.2, y3=-4.0, y4=-3.2, y5=-2.8, y6=-2.6):
    # Has m1(x=4), m2(x=8), AND m3(x=12) so the arch can stay deeper and steeper with ALL struts <= 4.9m!
    left_j = {
        "a1": (4.0, y1),
        "a2": (8.0, y2),
        "a3": (12.0, y3),
        "a4": (16.0, y4),
        "a5": (20.0, y5),
        "m1": (4.0, round(0.5 * y1, 1)),
        "m2": (8.0, round(0.5 * y2, 1)),
        "m3": (12.0, round(0.5 * y3, 1)),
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
        # Split verticals at x=4, 8, 12 + single verticals at 16, 20
        ("a1", "m1", "comp", False),
        ("m1", "T1", "comp", False),
        ("a2", "m2", "comp", False),
        ("m2", "T2", "comp", False),
        ("a3", "m3", "comp", False),
        ("m3", "T3", "comp", False),
        ("a4", "T4", "comp", False),
        ("a5", "T5", "comp", False),
        # Bracing & short diagonals (every single one <= 4.9m!)
        ("T0", "m1", "any", False),
        ("m1", "m2", "comp", False),
        ("m1", "T2", "comp", False),
        ("T1", "m2", "any", False),
        ("m2", "m3", "comp", False),
        ("m2", "T3", "comp", False),
        ("T2", "m3", "any", False),
        ("m3", "a4", "comp", True),
        ("m3", "T4", "comp", False),
        ("T3", "a4", "any", False),
        ("a4", "T5", "comp", False),
        ("T4", "a5", "any", False),
        ("a5", "T6", "comp", False),
        ("T5", "a6", "any", False),
        # Optional sub-cables from T0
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


if __name__ == "__main__":
    t0 = time.time()
    best_sc = 0
    best_des = None
    presets = [
        (-6.8, -5.2, -4.0, -3.2, -2.8, -2.6),
        (-6.6, -5.0, -3.8, -3.0, -2.6, -2.4),
        (-7.0, -5.5, -4.2, -3.3, -2.9, -2.7),
        (-6.5, -4.8, -3.6, -2.8, -2.4, -2.3),
        (-7.2, -5.4, -4.0, -3.1, -2.7, -2.5),
    ]
    for prm in presets:
        if time.time() - t0 > 22.0:
            break
        j, e, sg = gen_deep_split_arch(*prm)
        des, sc = size_from_minimal(j, e, sg)
        if des is None:
            continue
        pdes, psc = polish_discrete_beams(des, time_limit=3.0)
        ex = sim_py.evaluate_design(pdes, exact=True)
        print(f"DeepSplit {prm} -> exact={ex['score']} t, cost={ex['cost']:.2f}, beams={len(pdes['beams'])}")
        if ex["score"] > best_sc:
            best_sc = ex["score"]
            best_des = pdes
            sim_py.save_design(best_des, "cand_extra.json")
