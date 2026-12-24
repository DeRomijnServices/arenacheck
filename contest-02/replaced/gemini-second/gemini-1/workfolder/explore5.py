import ctypes
import json
import numpy as np
from explore3 import eval_blocks, ring_cells, COST_MAP

# Let's build a smart parameterized fort with cardinal-reinforced anti-ram lanes + compact repairable bunker!
def make_smart_fort(
    redundant_corners=False,
    r0_top=4,
    r1_top=3,
    r2_top=2,
    r3_pillar_top=2,
    r1_z1_mat="stone",
    r2_z1_mat="stone",
    r3_z1_mat="stone",
    top_mat="stone",
    # Anti-ram z=0 specification per ring r in 3..11:
    # tuple of (r, cardinal_halfwidth, cardinal_mat, diag_mat)
    # cardinal_halfwidth=2 means 10<=x<=13 or 10<=y<=13 (4 wide); 3 means 9<=x<=14 (6 wide)
    ram_spec=(),
):
    cell_type = {}
    def set_b(x, y, z, t):
        if not t:
            return
        if (x, y, z) in cell_type:
            if COST_MAP[t] > COST_MAP[cell_type[(x, y, z)]]:
                cell_type[(x, y, z)] = t
        else:
            cell_type[(x, y, z)] = t

    for r, hw, cmat, dmat in ram_spec:
        lo = 12 - hw
        hi = 11 + hw
        for x, y in ring_cells(r):
            is_card = (lo <= x <= hi) or (lo <= y <= hi)
            set_b(x, y, 0, cmat if is_card else dmat)

    bridges = []
    for x in [10, 11, 12, 13]:
        bridges.append(((x, 8), (x, 9), (x, 10)))
        bridges.append(((x, 15), (x, 14), (x, 13)))
    ys_we = [10, 11, 12, 13] if redundant_corners else [11, 12]
    for y in ys_we:
        bridges.append(((8, y), (9, y), (10, y)))
        bridges.append(((15, y), (14, y), (13, y)))

    for (x3, y3), (x2, y2), (x1, y1) in bridges:
        set_b(x3, y3, 0, "stone")
        set_b(x3, y3, 1, r3_z1_mat)
        for z in range(2, r3_pillar_top + 1):
            set_b(x3, y3, z, top_mat)

        set_b(x2, y2, 1, r2_z1_mat)
        for z in range(2, r2_top + 1):
            set_b(x2, y2, z, top_mat)

        set_b(x1, y1, 1, r1_z1_mat)
        for z in range(2, r1_top + 1):
            set_b(x1, y1, z, top_mat)

    for x, y in ring_cells(0):
        for z in range(2, r0_top + 1):
            set_b(x, y, z, top_mat)

    def repair_priority(item):
        (x, y, z), t = item
        r = max(max(11 - x, x - 12, 0), max(11 - y, y - 12, 0))
        if r == 3 and z <= 1:
            grp = 0
        elif r in (0, 1):
            grp = 1
        elif z == 0:
            grp = 2
        else:
            grp = 3
        return (grp, z, r, x, y)

    ordered = sorted(cell_type.items(), key=repair_priority)
    return [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in ordered]

# Test different ram_specs and bunker thicknesses!
ram_A = [
    (3, 3, "stone", "stone"),
    (4, 3, "stone", "wood"),
    (5, 3, "stone", "wood"),
    (6, 2, "stone", "wood"),
    (7, 2, "stone", "wood"),
    (8, 2, "stone", "wood"),
    (9, 2, "wood", "wood"),
]
ram_B = [
    (3, 3, "stone", "stone"),
    (4, 3, "stone", "stone"),
    (5, 3, "stone", "wood"),
    (6, 3, "stone", "wood"),
    (7, 2, "stone", "wood"),
    (8, 2, "stone", "wood"),
    (9, 2, "stone", "wood"),
    (10, 2, "wood", "wood"),
]
ram_C = [
    (3, 3, "stone", "stone"),
    (5, 3, "stone", "wood"),
    (6, 3, "stone", "wood"),
    (7, 3, "stone", "wood"),
    (8, 2, "stone", "wood"),
    (9, 2, "stone", "wood"),
    (10, 2, "stone", "wood"),
]

for name, kw in [
    ("S1: stone z1, cap(4,3,2,2) + ram_A", dict(r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2, ram_spec=ram_A)),
    ("S2: stone z1, cap(4,3,2,2) + ram_B", dict(r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2, ram_spec=ram_B)),
    ("S3: stone z1, cap(4,3,3,2) + ram_C (skip r=4 boulder zone!)", dict(r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2, ram_spec=ram_C)),
    ("S4: 16-br stone z1, cap(4,3,2,2) + ram_C", dict(redundant_corners=True, r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2, ram_spec=ram_C)),
    ("S5: iron r1_z1, stone r2/r3_z1, cap(4,3,3,2) + ram_C", dict(r1_z1_mat="iron", r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2, ram_spec=ram_C)),
    ("S6: iron r2_z1, stone r1/r3_z1, cap(4,3,3,2) + ram_C", dict(r2_z1_mat="iron", r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2, ram_spec=ram_C)),
    ("S7: stone z1, cap(5,4,3,2) + ram_C", dict(r0_top=5, r1_top=4, r2_top=3, r3_pillar_top=2, ram_spec=ram_C)),
]:
    blks = make_smart_fort(**kw)
    avg, se, err, cost, arr = eval_blocks(blks)
    if err == 0:
        pcts = np.percentile(arr, [10, 25, 50, 75, 90])
        print(f"{name:60s} -> cost={cost:4d} rep={1000-cost:3d} avg={avg:6.3f} +- {se:.3f} pcts={pcts}")
    else:
        print(f"{name:60s} -> INVALID err={err} cost={cost}")
