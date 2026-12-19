import ctypes
import json
import math
import time

lib = ctypes.CDLL("./libsim.dylib")
lib.create_dataset.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.create_dataset.restype = ctypes.c_void_p
lib.free_dataset.argtypes = [ctypes.c_void_p]
lib.free_dataset.restype = None
lib.evaluate_fort.argtypes = [
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.evaluate_fort.restype = ctypes.c_double

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
COST_MAP = {"wood": 1, "stone": 3, "iron": 14}
REV_TYPE = {1: "wood", 2: "stone", 3: "iron"}

class Simulator:
    def __init__(self, num_sieges=500, seed=12345):
        self.num_sieges = num_sieges
        self.ds = lib.create_dataset(num_sieges, seed)

    def __del__(self):
        if getattr(self, "ds", None):
            lib.free_dataset(self.ds)
            self.ds = None

    def eval_blocks(self, blocks, return_scores=False):
        n = len(blocks)
        arr_t = ctypes.c_int * n
        xs = arr_t(*(b[0] for b in blocks))
        ys = arr_t(*(b[1] for b in blocks))
        zs = arr_t(*(b[2] for b in blocks))
        ts = arr_t(*(b[3] if isinstance(b[3], int) else TYPE_MAP[b[3]] for b in blocks))
        if return_scores:
            out = (ctypes.c_int * self.num_sieges)()
            mean = lib.evaluate_fort(self.ds, n, xs, ys, zs, ts, out)
            return mean, list(out)
        else:
            return lib.evaluate_fort(self.ds, n, xs, ys, zs, ts, None)

def save_fort(blocks, path="fort.json"):
    data = {
        "blocks": [
            {"x": int(b[0]), "y": int(b[1]), "z": int(b[2]), "type": REV_TYPE[b[3]] if isinstance(b[3], int) else b[3]}
            for b in blocks
        ]
    }
    with open(path, "w") as f:
        json.dump(data, f)

def is_core(x, y, z):
    return z <= 1 and 11 <= x <= 12 and 11 <= y <= 12

if __name__ == "__main__":
    t0 = time.time()
    sim = Simulator(1000, seed=42)
    t1 = time.time()
    print(f"Created 1000 sieges in {t1 - t0:.3f}s")

    # Build a simple baseline stone box around core: x in 9..14, y in 9..14, z in 0..4
    blocks = []
    # Order bottom-up, inner-out!
    coords = []
    for z in range(5):
        for x in range(9, 15):
            for y in range(9, 15):
                if is_core(x, y, z):
                    continue
                dist = max(abs(x - 11.5), abs(y - 11.5))
                coords.append((z, dist, x, y))
    # Sort inner-first or z-first: note for repair, z=0 must precede z=1 at same (x,y)!
    # Actually sorting by (dist, z) STILL puts z=0 before z=1 at the SAME (x,y)!!
    # Wait: let's verify! At a fixed (x, y), dist is constant, so sorting by (dist, z) visits z=0,1,2,3,4 of inner ring BEFORE outer ring!
    coords.sort()
    cost = 0
    for z, dist, x, y in coords:
        if cost + 3 <= 500:
            blocks.append((x, y, z, 2))
            cost += 3

    t2 = time.time()
    mean, scores = sim.eval_blocks(blocks, return_scores=True)
    t3 = time.time()
    se = (sum((s - mean) ** 2 for s in scores) / (len(scores) * (len(scores) - 1))) ** 0.5
    se20 = (sum((s - mean) ** 2 for s in scores) / (len(scores) * 20)) ** 0.5
    print(f"Baseline stone box (cost={cost}, repair={1000-cost}): mean={mean:.3f} +- {se:.3f} (20-siege SD ~ {se20:.2f}) in {(t3-t2)*1000:.1f}ms")
    save_fort(blocks)
