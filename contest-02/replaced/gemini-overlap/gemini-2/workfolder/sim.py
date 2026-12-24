import ctypes
import json
import os

_lib_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sim.dylib")
lib = ctypes.CDLL(_lib_path)

class BlockSpec(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("z", ctypes.c_int),
        ("type", ctypes.c_int),
    ]

lib.validate_fort.argtypes = [ctypes.c_int, ctypes.POINTER(BlockSpec), ctypes.POINTER(ctypes.c_int)]
lib.validate_fort.restype = ctypes.c_int

lib.create_siege_pool.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.create_siege_pool.restype = ctypes.c_void_p

lib.free_siege_pool.argtypes = [ctypes.c_void_p]
lib.free_siege_pool.restype = None

lib.evaluate_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(BlockSpec),
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
]
lib.evaluate_fort.restype = ctypes.c_double

TYPE_TO_INT = {"wood": 1, "stone": 2, "iron": 3}
INT_TO_TYPE = {1: "wood", 2: "stone", 3: "iron"}
COST = {1: 1, 2: 3, 3: 14, "wood": 1, "stone": 3, "iron": 14}
ERR_NAMES = {
    0: "OK",
    1: "outside grid",
    2: "unknown type",
    3: "inside core",
    4: "forbidden ground ring",
    5: "duplicate cell",
    6: "over budget",
    7: "unsupported block",
}

def blocks_to_c(blocks):
    n = len(blocks)
    arr = (BlockSpec * n)()
    for i, b in enumerate(blocks):
        if isinstance(b, tuple):
            arr[i].x, arr[i].y, arr[i].z, arr[i].type = b[0], b[1], b[2], (b[3] if isinstance(b[3], int) else TYPE_TO_INT[b[3]])
        else:
            arr[i].x = b["x"]
            arr[i].y = b["y"]
            arr[i].z = b["z"]
            t = b["type"]
            arr[i].type = t if isinstance(t, int) else TYPE_TO_INT[t]
    return n, arr

def validate(blocks):
    n, arr = blocks_to_c(blocks)
    cost = ctypes.c_int(0)
    err = lib.validate_fort(n, arr, ctypes.byref(cost))
    return err, ERR_NAMES.get(err, f"err {err}"), cost.value

class SiegePool:
    def __init__(self, n_sieges=400, seed=12345):
        self.n = n_sieges
        self.ptr = lib.create_siege_pool(n_sieges, seed)

    def eval(self, blocks, return_scores=False):
        n, arr = blocks_to_c(blocks)
        if return_scores:
            scores = (ctypes.c_int * self.n)()
            avg = lib.evaluate_fort(n, arr, self.ptr, self.n, scores)
            return avg, list(scores)
        else:
            avg = lib.evaluate_fort(n, arr, self.ptr, self.n, None)
            return avg

    def __del__(self):
        if getattr(self, "ptr", None):
            lib.free_siege_pool(self.ptr)
            self.ptr = None

def save_fort(blocks, path="fort.json"):
    out = []
    for b in blocks:
        if isinstance(b, tuple):
            t = INT_TO_TYPE[b[3]] if isinstance(b[3], int) else b[3]
            out.append({"x": int(b[0]), "y": int(b[1]), "z": int(b[2]), "type": t})
        else:
            t = INT_TO_TYPE[b["type"]] if isinstance(b["type"], int) else b["type"]
            out.append({"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]), "type": t})
    with open(path, "w") as f:
        json.dump({"blocks": out}, f, separators=(",", ":"))
