import ctypes
import json
import os

_lib_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.dylib")
lib = ctypes.CDLL(_lib_path)

TYPE_TO_INT = {"wood": 1, "stone": 2, "iron": 3}
INT_TO_TYPE = {1: "wood", 2: "stone", 3: "iron"}
COST = {1: 1, 2: 3, 3: 14, "wood": 1, "stone": 3, "iron": 14}

class BlockSpec(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("z", ctypes.c_int),
        ("type", ctypes.c_int),
    ]

lib.alloc_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.alloc_sieges.restype = ctypes.c_void_p

lib.free_sieges.argtypes = [ctypes.c_void_p]
lib.free_sieges.restype = None

lib.validate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
lib.validate_fort.restype = ctypes.c_int

lib.evaluate_fort.argtypes = [
    ctypes.POINTER(BlockSpec),
    ctypes.c_int,
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
]
lib.evaluate_fort.restype = ctypes.c_double

class Simulator:
    def __init__(self, n_sieges=200, seed=12345):
        self.n_sieges = n_sieges
        self.ptr = lib.alloc_sieges(n_sieges, seed)

    def __del__(self):
        if getattr(self, "ptr", None):
            lib.free_sieges(self.ptr)
            self.ptr = None

    def to_c_blocks(self, blocks):
        n = len(blocks)
        arr = (BlockSpec * n)()
        for i, b in enumerate(blocks):
            t = b["type"] if isinstance(b, dict) else b[3]
            if isinstance(t, str):
                t = TYPE_TO_INT[t]
            if isinstance(b, dict):
                arr[i] = BlockSpec(b["x"], b["y"], b["z"], t)
            else:
                arr[i] = BlockSpec(b[0], b[1], b[2], t)
        return arr, n

    def validate(self, blocks):
        arr, n = self.to_c_blocks(blocks)
        cost = ctypes.c_int(0)
        err = lib.validate_fort(arr, n, ctypes.byref(cost))
        return err, cost.value

    def evaluate(self, blocks, return_scores=False):
        arr, n = self.to_c_blocks(blocks)
        if return_scores:
            scores = (ctypes.c_int * self.n_sieges)()
            avg = lib.evaluate_fort(arr, n, self.ptr, self.n_sieges, scores)
            return avg, list(scores)
        else:
            avg = lib.evaluate_fort(arr, n, self.ptr, self.n_sieges, None)
            return avg

def save_fort(blocks, path="fort.json"):
    out = []
    for b in blocks:
        if isinstance(b, dict):
            out.append({"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]), "type": b["type"] if isinstance(b["type"], str) else INT_TO_TYPE[b["type"]]})
        else:
            out.append({"x": int(b[0]), "y": int(b[1]), "z": int(b[2]), "type": b[3] if isinstance(b[3], str) else INT_TO_TYPE[b[3]]})
    with open(path, "w") as f:
        json.dump({"blocks": out}, f)

if __name__ == "__main__":
    import time
    t0 = time.time()
    sim = Simulator(200, 42)
    print(f"Generated 200 sieges in {time.time() - t0:.3f}s")
    # Build a simple stone shell around core x in 9..14, y in 9..14, z in 0..3
    blocks = []
    # Sort radially from core outward, z bottom-up!
    cells = []
    for x in range(9, 15):
        for y in range(9, 15):
            for z in range(0, 4):
                if x in (11, 12) and y in (11, 12) and z in (0, 1):
                    continue
                dist = max(abs(x - 11.5), abs(y - 11.5), abs(z - 0.5))
                cells.append((dist, z, x, y))
    # Must respect z bottom-up within each (x, y) column!
    # Wait: if we sort by (xy_dist, z), within every (x, y) column z is strictly increasing 0, 1, 2, 3!
    cells.sort(key=lambda item: (max(abs(item[2] - 11.5), abs(item[3] - 11.5)), item[1]))
    for _, z, x, y in cells:
        blocks.append((x, y, z, 2)) # stone
    err, cost = sim.validate(blocks)
    t1 = time.time()
    avg = sim.evaluate(blocks)
    print(f"Baseline: err={err}, n={len(blocks)}, cost={cost}, avg={avg:.3f} (eval in {(time.time()-t1)*1000:.1f}ms)")
    save_fort(blocks)
