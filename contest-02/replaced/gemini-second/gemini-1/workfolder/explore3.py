import ctypes
import json
import time
import numpy as np

lib = ctypes.CDLL("./libsim.dylib")
lib.init_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.eval_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
]
lib.eval_fort.restype = ctypes.c_double

N = 2000
lib.init_sieges(N, 20261222)

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
COST_MAP = {"wood": 1, "stone": 3, "iron": 14}

def eval_blocks(blocks, n_eval=2000):
    n = len(blocks)
    xs = (ctypes.c_int * n)(*[b["x"] for b in blocks])
    ys = (ctypes.c_int * n)(*[b["y"] for b in blocks])
    zs = (ctypes.c_int * n)(*[b["z"] for b in blocks])
    ts = (ctypes.c_int * n)(*[TYPE_MAP[b["type"]] for b in blocks])
    err = ctypes.c_int(0)
    scores = (ctypes.c_int * n_eval)()
    avg = lib.eval_fort(n, xs, ys, zs, ts, n_eval, ctypes.byref(err), scores)
    cost = sum(COST_MAP[b["type"]] for b in blocks)
    arr = np.frombuffer(scores, dtype=np.int32) if err.value == 0 else np.zeros(1)
    se = arr.std() / np.sqrt(n_eval) if err.value == 0 else 0.0
    return avg, se, err.value, cost, arr

def ring_cells(r):
    return [(x, y) for y in range(24) for x in range(24)
            if max(max(11 - x, x - 12, 0), max(11 - y, y - 12, 0)) == r]

# Exact minimal 12 bridges from r=3 -> r=2 -> r=1 to support all 12 cells of r=1 at z=1:
# Or 16 bridges (gives double redundant support to all 4 corners of r=1!).
# Wait: let's compare 12 vs 16 bridges, and test shielding z=2..H above r=0, r=1, r=2, r=3!
def make_bunker(
    redundant_corners=False,
    r0_top=5,          # core cap z=2..r0_top
    r1_top=4,          # r=1 ablative stone z=2..r1_top above z=1 iron
    r2_top=3,          # r=2 ablative stone z=2..r2_top above z=1 iron bridge
    r3_pillar_top=3,   # r=3 ablative stone z=2..r3_pillar_top above pillar
    r3_ground_mat="stone",
    r3_z1_mat="iron",
    r2_z1_mat="iron",
    r1_z1_mat="iron",
    ram_rings=((3, "stone"), (5, "wood"), (6, "wood"), (7, "wood"), (8, "wood")),
    top_mat="stone",
):
    cell_type = {}

    def set_b(x, y, z, t):
        # Keep stronger material if already set
        if (x, y, z) in cell_type:
            if COST_MAP[t] > COST_MAP[cell_type[(x, y, z)]]:
                cell_type[(x, y, z)] = t
        else:
            cell_type[(x, y, z)] = t

    # 1. Anti-ram z=0 rings first
    for r, mat in ram_rings:
        for x, y in ring_cells(r):
            set_b(x, y, 0, mat)

    # 2. Pillars on r=3, bridges on r=2, baseplate on r=1
    bridges = []
    # North & South (x=11,12 always; plus x=10,13 for corners!)
    for x in [10, 11, 12, 13]:
        bridges.append(((x, 8), (x, 9), (x, 10)))
        bridges.append(((x, 15), (x, 14), (x, 13)))
    # West & East (y=11,12; plus y=10,13 if redundant_corners)
    ys_we = [10, 11, 12, 13] if redundant_corners else [11, 12]
    for y in ys_we:
        bridges.append(((8, y), (9, y), (10, y)))
        bridges.append(((15, y), (14, y), (13, y)))

    for (x3, y3), (x2, y2), (x1, y1) in bridges:
        set_b(x3, y3, 0, r3_ground_mat)
        set_b(x3, y3, 1, r3_z1_mat)
        for z in range(2, r3_pillar_top + 1):
            set_b(x3, y3, z, top_mat)

        set_b(x2, y2, 1, r2_z1_mat)
        for z in range(2, r2_top + 1):
            set_b(x2, y2, z, top_mat)

        set_b(x1, y1, 1, r1_z1_mat)
        for z in range(2, r1_top + 1):
            set_b(x1, y1, z, top_mat)

    # 3. Core cap r=0
    for x, y in ring_cells(0):
        for z in range(2, r0_top + 1):
            set_b(x, y, z, top_mat)

    # ORDER MATTERS FOR REPAIRS!
    # Put structural pillars (r=3 z=0, z=1) FIRST, then core cap + r=1 + r=2 bottom-up (z increasing!),
    # then anti-ram z=0 rings (or anti-ram z=0 rings right after pillars so rams never break through!).
    def repair_priority(item):
        (x, y, z), t = item
        r = max(max(11 - x, x - 12, 0), max(11 - y, y - 12, 0))
        # Always z ascending within any column!
        # Priority group:
        # 0: r=3 z=0,1 pillars & r=0 core cap & r=1 ablative shell
        # 1: anti-ram z=0 rings (innermost first!)
        # 2: outer ablative layers (r=2, r=3 z>=2)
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

configs = [
    ("B1: 12-br iron z1, stone cap(5,4,3,3), ram(3s,5-8w)", dict(
        redundant_corners=False, r0_top=5, r1_top=4, r2_top=3, r3_pillar_top=3,
        ram_rings=((3, "stone"), (5, "wood"), (6, "wood"), (7, "wood"), (8, "wood"))
    )),
    ("B2: 12-br iron z1, stone cap(4,3,2,2), ram(3s,4s,6-9w)", dict(
        redundant_corners=False, r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2,
        ram_rings=((3, "stone"), (4, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"))
    )),
    ("B3: 12-br stone r3z1 + iron r2/r1 z1, cap(4,3,3,2), ram(3s,6-10w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2,
        ram_rings=((3, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood"))
    )),
    ("B4: 16-br stone r3z1 + iron r2/r1 z1, cap(4,3,2,2), ram(3s,6-9w)", dict(
        redundant_corners=True, r3_z1_mat="stone", r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2,
        ram_rings=((3, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"))
    )),
    ("B5: 12-br all-stone z1, cap(4,3,3,2), ram(3s,6-10w) [more repair $$]", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2,
        ram_rings=((3, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood"))
    )),
    ("B6: 12-br iron r1/r2 z1, stone r3z1, wood top!, ram(3s,6-10w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r0_top=5, r1_top=4, r2_top=3, r3_pillar_top=3,
        top_mat="wood",
        ram_rings=((3, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood"))
    )),
]

for name, kw in configs:
    blks = make_bunker(**kw)
    avg, se, err, cost, arr = eval_blocks(blks)
    if err == 0:
        pcts = np.percentile(arr, [10, 25, 50, 75, 90])
        print(f"{name:62s} -> cost={cost:4d} avg={avg:6.3f} +- {se:.3f} pcts={pcts}")
    else:
        print(f"{name:62s} -> INVALID err={err} cost={cost}")
