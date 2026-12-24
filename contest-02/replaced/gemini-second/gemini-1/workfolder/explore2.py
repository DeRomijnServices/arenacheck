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

# Wait: what is the CHEAPEST, MOST REPAIRABLE way to protect the core against boulders AND rams?
# Think!
# Idea 1: Core cap + overhang dome from core cap ONLY vs bridge from r=3!
# Wait: from core top {11,12}x{11,12} at z=2 (4 cells):
#   1 sideways step reaches ALL non-corner cells of r=1 at z=2: (10,11,2),(10,12,2),(13,11,2),(13,12,2),(11,10,2),(12,10,2),(11,13,2),(12,13,2) (8 cells)
#   2 sideways steps reaches:
#     - the 4 corners of r=1 at z=2: (10,10,2), (10,13,2), (13,10,2), (13,13,2)
#     - AND the 8 cardinal cells of r=2 at z=2: (9,11,2),(9,12,2)...!
#   Wait: what about z=1 around the core (r=1, z=1)? Can support go DOWN from z=2 to z=1?
#   NO! "Support never passes downward."
#   So r=1 at z=1 MUST either:
#     (a) be supported from r=3 z=0->1 -> r=2 z=1 (1 step) -> r=1 z=1 (2 steps), OR
#     (b) NOT have blocks at r=1 z=1, and instead stop low boulders at r=3 z=0..3 (or r=3 + r=4)!
# WAIT A SECOND!
# Let's check BOTH (a) and (b)!
# In (b) ("100% REPAIRABLE"):
# Suppose we put:
#   - Core top tower r=0 (4 cells) at z=2, 3, 4, 5 (blocks steep boulders aiming at core!)
#   - What boulders can STILL hit the core {11,12}x{11,12}x{0,1} WITHOUT hitting r=0 z=2..5?!
#     Let's check what height z those remaining core-hitting boulders have when they cross r=3 (8..15)!

# Let's Test (b): Core tower r=0 z=2..5 + r=3 wall z=0..4 + z=0 anti-ram rings!
# Wait: earlier Concept A had r=3 wall z=0..4 + core z=2..5 and ONLY got 2.389! WHY?!
# Let's check Concept A's score distribution and why it died!
for r3_h in [4, 5, 6]:
    for ram_setup in [
        [(3, "stone"), (4, "stone"), (5, "stone"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood")],
        [(3, "stone"), (4, "stone"), (5, "stone"), (6, "stone"), (8, "wood"), (9, "wood"), (10, "wood")],
    ]:
        blocks = []
        used = set()
        def add(x, y, z, t):
            if (x, y, z) not in used:
                used.add((x, y, z))
                blocks.append({"x": x, "y": y, "z": z, "type": t})
        # Core tower z=2..6
        for z in range(2, 7):
            for x, y in ring_cells(0):
                add(x, y, z, "stone")
        # Anti-ram z=0
        for r, mat in ram_setup:
            for x, y in ring_cells(r):
                add(x, y, 0, mat)
        # r=3 wall z=1..r3_h
        for z in range(1, r3_h):
            for x, y in ring_cells(3):
                add(x, y, z, "stone")
        avg, se, err, cost, arr = eval_blocks(blocks)
        if err == 0:
            pcts = np.percentile(arr, [10, 25, 50, 75, 90])
            print(f"PureRepair r3_h={r3_h} cost={cost:4d} -> avg={avg:6.3f} +- {se:.3f} pcts={pcts}")
        else:
            print(f"PureRepair r3_h={r3_h} INVALID err={err} cost={cost}")

# Now test (a): Close-in r=1 z=1..3 + r=0 z=2..4 + strong z=0 anti-ram!
for base_mat in ["iron", "stone"]:
    for top_mat in ["stone", "wood"]:
        blocks = []
        used = set()
        def add(x, y, z, t):
            if (x, y, z) not in used:
                used.add((x, y, z))
                blocks.append({"x": x, "y": y, "z": z, "type": t})
        # Core cap z=2..4
        for z in [2, 3, 4]:
            for x, y in ring_cells(0):
                add(x, y, z, "stone")
        # Support pillars at r=3: ONLY 8 pillars needed to support ALL 12 cells of r=1 at z=1?!
        # WAIT A SECOND! Check which pillars on r=3 support r=1 z=1:
        # Non-corners of r=1: (10,11),(10,12) -> need (8,11),(8,12) -> (9,11),(9,12) -> (10,11),(10,12)!
        # Corners of r=1: (10,10) -> 1 step from (10,11)?? NO, (10,11) already has 2 steps!
        # (10,10) needs (8,10)->(9,10)->(10,10) OR (10,8)->(10,9)->(10,10)!
        # So x in 10..13 on y=8,15 AND y in 10..13 on x=8,15 = 16 pillars (or just 12 if corners share)!
        for x, y in ring_cells(3):
            if 10 <= x <= 13 or 10 <= y <= 13:
                add(x, y, 0, "stone")
                add(x, y, 1, base_mat)
        for x, y in ring_cells(2):
            if 10 <= x <= 13 or 10 <= y <= 13:
                add(x, y, 1, base_mat)
        for x, y in ring_cells(1):
            add(x, y, 1, base_mat)
        for z in [2, 3]:
            for x, y in ring_cells(1):
                add(x, y, z, top_mat)
        # Strong anti-ram rings at z=0!
        for r, mat in [(3, "stone"), (4, "stone"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood")]:
            for x, y in ring_cells(r):
                add(x, y, 0, mat)
        avg, se, err, cost, arr = eval_blocks(blocks)
        if err == 0:
            pcts = np.percentile(arr, [10, 25, 50, 75, 90])
            print(f"CloseShell base={base_mat:5s} top={top_mat:5s} cost={cost:4d} -> avg={avg:6.3f} +- {se:.3f} pcts={pcts}")
        else:
            print(f"CloseShell base={base_mat:5s} top={top_mat:5s} INVALID err={err} cost={cost}")
