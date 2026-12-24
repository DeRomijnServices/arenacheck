import ctypes
import json
import os
import time

lib = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.dylib"))

class BlockSpec(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("z", ctypes.c_int),
        ("type", ctypes.c_int),
    ]

lib.validate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
lib.validate_fort.restype = ctypes.c_int

lib.init_bank.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.init_bank.restype = None

lib.free_bank.argtypes = []
lib.free_bank.restype = None

lib.eval_fort_bank.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
lib.eval_fort_bank.restype = ctypes.c_double

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
INV_TYPE = {1: "wood", 2: "stone", 3: "iron"}
ERR_NAMES = {
    0: "OK",
    1: "outside grid",
    2: "unknown type",
    3: "inside core",
    4: "forbidden ground around core",
    5: "duplicate cell",
    6: "over budget",
    7: "unsupported block",
}

def to_c_blocks(blocks):
    arr = (BlockSpec * len(blocks))()
    for i, b in enumerate(blocks):
        t = b["type"] if isinstance(b["type"], int) else TYPE_MAP[b["type"]]
        arr[i] = BlockSpec(b["x"], b["y"], b["z"], t)
    return arr

def validate(blocks):
    arr = to_c_blocks(blocks)
    cost = ctypes.c_int(0)
    rc = lib.validate_fort(arr, len(blocks), ctypes.byref(cost))
    return rc, ERR_NAMES.get(rc, f"err {rc}"), cost.value

def evaluate(blocks, n_sieges=0, return_scores=False):
    arr = to_c_blocks(blocks)
    if return_scores:
        assert n_sieges > 0
        scores = (ctypes.c_int * n_sieges)()
        mean = lib.eval_fort_bank(arr, len(blocks), n_sieges, scores)
        return mean, list(scores)
    else:
        return lib.eval_fort_bank(arr, len(blocks), n_sieges, None)

def save_fort(blocks, path="fort.json"):
    out = {"blocks": [
        {"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]),
         "type": INV_TYPE[b["type"]] if isinstance(b["type"], int) else b["type"]}
        for b in blocks
    ]}
    with open(path, "w") as f:
        json.dump(out, f)

if __name__ == "__main__":
    t0 = time.time()
    lib.init_bank(2000, 123456789)
    print(f"Init 2000 sieges in {time.time() - t0:.3f}s")
    mean0 = evaluate([], 2000)
    print(f"Empty fort mean waves: {mean0:.3f}")
