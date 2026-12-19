import ctypes
import json
import math
import random
import time

lib = ctypes.CDLL("./libsim.dylib")

class BlockSpec(ctypes.Structure):
    _fields_ = [("x", ctypes.c_int), ("y", ctypes.c_int), ("z", ctypes.c_int), ("type", ctypes.c_int)]

lib.validate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
lib.validate_fort.restype = ctypes.c_int

lib.simulate_many.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.c_int, ctypes.c_uint64, ctypes.POINTER(ctypes.c_int)]
lib.simulate_many.restype = ctypes.c_double

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
INV_TYPE = {1: "wood", 2: "stone", 3: "iron"}
ERR_NAMES = {0: "OK", 1: "outside", 2: "bad_type", 3: "in_core", 4: "duplicate", 5: "over_budget", 6: "unsupported"}

def to_c_blocks(blocks):
    n = len(blocks)
    arr = (BlockSpec * n)()
    for i, b in enumerate(blocks):
        t = b["type"] if isinstance(b["type"], int) else TYPE_MAP[b["type"]]
        arr[i].x = b["x"]
        arr[i].y = b["y"]
        arr[i].z = b["z"]
        arr[i].type = t
    return arr, n

def validate(blocks):
    arr, n = to_c_blocks(blocks)
    cost = ctypes.c_int(0)
    rc = lib.validate_fort(arr, n, ctypes.byref(cost))
    return rc, ERR_NAMES.get(rc, str(rc)), cost.value

def evaluate(blocks, nruns=500, seed=424242):
    arr, n = to_c_blocks(blocks)
    scores = (ctypes.c_int * nruns)()
    avg = lib.simulate_many(arr, n, nruns, seed, scores)
    sc_list = [scores[i] for i in range(nruns)]
    mean = avg
    var = sum((s - mean) ** 2 for s in sc_list) / max(1, nruns - 1)
    se = math.sqrt(var / nruns)
    return mean, se, sc_list

def save_fort(blocks, path="fort.json"):
    out = []
    for b in blocks:
        t = INV_TYPE[b["type"]] if isinstance(b["type"], int) else b["type"]
        out.append({"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]), "type": t})
    with open(path, "w") as f:
        json.dump({"blocks": out}, f)

if __name__ == "__main__":
    # Quick benchmark with a tight stone shell around the core
    blocks = []
    for z in range(0, 4):
        for x in range(9, 15):
            for y in range(9, 15):
                if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                    continue
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    rc, msg, cost = validate(blocks)
    t0 = time.time()
    mean, se, sc = evaluate(blocks, nruns=1000)
    dt = time.time() - t0
    print(f"Tight 6x6x4 stone shell: valid={msg}, blocks={len(blocks)}, cost={cost}, 1000-run avg={mean:.3f} +- {se:.3f} in {dt:.3f}s")
