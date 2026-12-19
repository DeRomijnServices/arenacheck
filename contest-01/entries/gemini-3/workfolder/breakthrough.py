from sim import Simulator, save_fort
from diag_and_opt import diagnose
from polish import CLASSES, CLASS_CELLS, bd_to_blocks, apply_class

sim400 = Simulator(400, 20261219)
sim2000 = Simulator(2000, 27182818)

def build_from_spec(spec, prio_fn=None):
    """spec: list of (dmin, dmax, z_range, mat)"""
    bd = {}
    for (dmin, dmax, z_iter, mat) in spec:
        for z in z_iter:
            try:
                ci = CLASSES.index((dmin, dmax, z))
            except ValueError:
                continue
            bd = apply_class(bd, ci, mat)
    return bd_to_blocks(bd, prio_fn), bd

experiments = [
    ("Base Comp4 (ref)", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, range(0, 5), 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, range(0, 4), 2),
        (1.5, 2.5, range(0, 4), 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2), (3.5, 3.5, [0], 2),
        (0.5, 4.5, [0], 2), (1.5, 4.5, [0], 2), (2.5, 4.5, [0], 2), (3.5, 4.5, [0], 2),
        (0.5, 5.5, [0], 2), (1.5, 5.5, [0], 2), (2.5, 5.5, [0], 2), (3.5, 5.5, [0], 2),
    ]),
    ("B1: Iron z0 (r2_ortho) + r3 stone + r4 stone ONLY", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, range(1, 5), 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, range(0, 4), 2),
        (1.5, 2.5, range(0, 4), 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2),
    ]),
    ("B2: Iron z0 (r2_ortho + r2_diag) + r3 stone (NO r4!)", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, range(1, 5), 2),
        (1.5, 1.5, [0], 3), (1.5, 1.5, range(1, 4), 2),
        (0.5, 2.5, range(0, 4), 2),
        (1.5, 2.5, range(0, 4), 2),
    ]),
    ("B3: Iron z0 (r2_ortho + r3_ortho) + NO r4..6!", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, range(1, 5), 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, [0], 3), (0.5, 2.5, range(1, 4), 2),
        (1.5, 2.5, [0], 3), (1.5, 2.5, range(1, 4), 2),
    ]),
    ("B4: Leaner r3 (z0..2 only!) + Iron z0 r2 + r4 z0 stone", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, range(1, 5), 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, range(0, 3), 2),
        (1.5, 2.5, range(0, 3), 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2),
    ]),
    ("B5: Wood-core inside Stone Fire-Shield + Iron z0!", [
        # Inner checkerboard wood/stone (no fire spread even if outer stone breaks!)
        (0.5, 0.5, [2, 3], 12), (0.5, 0.5, [4, 5], 2), # stone cap on top!
        (0.5, 1.5, [0], 3), (0.5, 1.5, [1, 2], 12), (0.5, 1.5, [3, 4], 2), # stone upper skin!
        (1.5, 1.5, [0, 1], 12), (1.5, 1.5, [2, 3], 2), # stone outer corner skin!
        (0.5, 2.5, range(0, 4), 2), # pure stone outer wall!
        (1.5, 2.5, range(0, 4), 2), # pure stone outer wall!
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2),
    ]),
    ("B6: Pure Wood inner (z2,3 & r2 z1,2) inside Stone shell + Iron z0!", [
        (0.5, 0.5, [2, 3], 1), (0.5, 0.5, [4, 5], 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, [1, 2], 1), (0.5, 1.5, [3, 4], 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, range(0, 4), 2),
        (1.5, 2.5, range(0, 4), 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2),
    ]),
    ("B7: Ultra-Tight r2 ONLY (Iron core20 + Stone z2..5 + r3..4 z0 stone)!", [
        (0.5, 0.5, [2], 3), (0.5, 0.5, [3, 4, 5], 2),
        (0.5, 1.5, [0, 1], 3), (0.5, 1.5, [2, 3, 4], 2),
        (1.5, 1.5, [0], 2), (1.5, 1.5, [1, 2, 3], 2),
        (0.5, 2.5, [0], 2), (1.5, 2.5, [0], 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2), (2.5, 3.5, [0], 2),
    ]),
    ("B8: Ultra-Tight r2 + r3_ortho ONLY (no r3_1!) + Iron z0 r2!", [
        (0.5, 0.5, range(2, 6), 2),
        (0.5, 1.5, [0], 3), (0.5, 1.5, range(1, 5), 2),
        (1.5, 1.5, range(0, 4), 2),
        (0.5, 2.5, range(0, 4), 2),
        (1.5, 2.5, [0], 2),
        (0.5, 3.5, [0], 2), (1.5, 3.5, [0], 2),
    ]),
]

for name, spec in experiments:
    b, _ = build_from_spec(spec)
    diagnose(b, name[:40])
