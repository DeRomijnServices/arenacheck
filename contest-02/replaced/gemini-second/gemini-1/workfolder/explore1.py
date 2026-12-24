import ctypes
import json
import time
import numpy as np

lib = ctypes.CDLL("./libsim.dylib")
lib.init_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.eval_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.eval_fort.restype = ctypes.c_double
lib.compute_hit_heatmap.argtypes = [
    ctypes.c_int, ctypes.c_int,
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
]

N = 2000
lib.init_sieges(N, 987654321)

cb = np.zeros(24 * 24 * 10, dtype=np.int32)
mb = np.zeros(24 * 24 * 10, dtype=np.int32)
fh = np.zeros(24 * 24 * 10, dtype=np.int32)
rh = np.zeros(24 * 24 * 10, dtype=np.int32)
lib.compute_hit_heatmap(
    N, 25,
    cb.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    mb.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    fh.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    rh.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
)
fh3 = fh.reshape((10, 24, 24))
print("Firepot hits per cell over 25 waves by ring r and z=0..3:")
for r in range(0, 12):
    cells = [(x, y) for y in range(24) for x in range(24)
             if max(max(11 - x, x - 12, 0), max(11 - y, y - 12, 0)) == r]
    nc = len(cells)
    vals = [sum(fh3[z, y, x] for x, y in cells) / (N * nc) for z in range(4)]
    print(f"  r={r:2d} ({nc:2d}c): z0={vals[0]:.2f} z1={vals[1]:.2f} z2={vals[2]:.2f} z3={vals[3]:.2f}")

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
    t0 = time.time()
    avg = lib.eval_fort(n, xs, ys, zs, ts, n_eval, ctypes.byref(err), scores)
    dt = time.time() - t0
    cost = sum(COST_MAP[b["type"]] for b in blocks)
    arr = np.frombuffer(scores, dtype=np.int32)
    se = arr.std() / np.sqrt(n_eval) if err.value == 0 else 0.0
    return avg, se, err.value, cost, dt, arr

def ring_cells(r):
    return [(x, y) for y in range(24) for x in range(24)
            if max(max(11 - x, x - 12, 0), max(11 - y, y - 12, 0)) == r]

# Concept A: Purely repairable!
# - Core top tower r=0 (4 cells), z=2..5 stone
# - r=3 ground wall (8..15, 28 cells), z=0..5 stone (sorted bottom-up so columns repair cleanly!)
# - Outer anti-ram wood rings at z=0, r=6 and r=8 (checkerboard or disconnected from fire? Wait: check z=0 fire hits at r=6,7,8!)
def make_concept_a(r3_h=5, core_h=5, ram_rings=(5, 6, 7), wall_mat="stone", core_mat="stone"):
    blocks = []
    # Priority 1 for repair: core top z=2..core_h
    for z in range(2, 2 + core_h):
        for x, y in ring_cells(0):
            blocks.append({"x": x, "y": y, "z": z, "type": core_mat})
    # Priority 2: anti-ram z=0 rings
    for r in ram_rings:
        for x, y in ring_cells(r):
            # Disconnected wood or stone? Let's test!
            blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    # Priority 3: r=3 wall bottom-up
    for z in range(0, r3_h):
        for x, y in ring_cells(3):
            blocks.append({"x": x, "y": y, "z": z, "type": wall_mat})
    return blocks

# Concept B: Close-in iron overhang shell around core (r=1 z=1..3 supported from r=3 z=1 bridges + core top!)
def make_concept_b():
    blocks = []
    used = set()
    def add(x, y, z, t):
        if (x, y, z) not in used:
            used.add((x, y, z))
            blocks.append({"x": x, "y": y, "z": z, "type": t})

    # Core cap: z=2,3,4
    for z in [2, 3, 4]:
        for x, y in ring_cells(0):
            add(x, y, z, "iron" if z == 2 else "stone")

    # Bridges at z=0,1 on r=3, and iron overhangs at z=1 on r=2 and r=1 (non-corners + corners)
    # Wait: if r=3 z=0,1 are iron or stone pillars at cardinal lines x in 10..13 or y in 10..13:
    for x, y in ring_cells(3):
        if 10 <= x <= 13 or 10 <= y <= 13:
            add(x, y, 0, "stone")
            add(x, y, 1, "iron")
    for x, y in ring_cells(2):
        if 10 <= x <= 13 or 10 <= y <= 13:
            add(x, y, 1, "iron")
    for x, y in ring_cells(1):
        add(x, y, 1, "iron")
    # Above r=1 z=1 iron base, put repairable stone z=2, 3!
    for z in [2, 3]:
        for x, y in ring_cells(1):
            add(x, y, z, "stone")
    # Anti-ram rings at z=0 r=6, 7, 8 (wood)
    for r in [6, 7, 8]:
        for x, y in ring_cells(r):
            add(x, y, 0, "wood")
    return blocks

# Concept C: Double ground wall (r=3 and r=4) + core cap, 100% repairable!
def make_concept_c():
    blocks = []
    # Core cap z=2..5 stone
    for z in range(2, 6):
        for x, y in ring_cells(0):
            blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # Anti-ram z=0 rings r=6, 7
    for r in [6, 7]:
        for x, y in ring_cells(r):
            blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    # r=3 stone wall z=0..5 (skip extreme corners to save coins?)
    for z in range(0, 5):
        for x, y in ring_cells(3):
            blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    return blocks

for name, blks in [
    ("Concept A (r3 h=5 stone, core h=4, ram 6,7)", make_concept_a(5, 4, (6, 7))),
    ("Concept A (r3 h=6 stone, core h=4, ram 6,7)", make_concept_a(6, 4, (6, 7))),
    ("Concept A (r3 h=4 stone, core h=4, ram 6,7)", make_concept_a(4, 4, (6, 7))),
    ("Concept B (close iron overhang + stone + ram 6,7,8)", make_concept_b()),
    ("Concept C (r3 h=5, core 4, ram 6,7)", make_concept_c()),
]:
    avg, se, err, cost, dt, arr = eval_blocks(blks)
    print(f"{name:52s} -> avg={avg:6.3f} +- {se:.3f} (err={err}, n={len(blks)}, cost={cost}, {dt*1000:.1f}ms)")
