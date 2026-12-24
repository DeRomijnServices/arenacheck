import ctypes
import json
import os
import time

_lib = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.dylib"))

_lib.init_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
_lib.init_sieges.restype = None

_lib.validate_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
_lib.validate_fort.restype = ctypes.c_int

_lib.eval_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
]
_lib.eval_fort.restype = ctypes.c_double

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
REV_TYPE = {1: "wood", 2: "stone", 3: "iron"}
COST_MAP = {1: 1, 2: 3, 3: 14}


def init_sieges(num_sieges=1000, seed=12345):
    _lib.init_sieges(num_sieges, seed)


def to_arrays(blocks):
    n = len(blocks)
    arr_t = ctypes.c_int * max(1, n)
    xs = arr_t()
    ys = arr_t()
    zs = arr_t()
    ts = arr_t()
    for i, b in enumerate(blocks):
        xs[i] = b[0]
        ys[i] = b[1]
        zs[i] = b[2]
        ts[i] = b[3] if isinstance(b[3], int) else TYPE_MAP[b[3]]
    return n, xs, ys, zs, ts


def validate(blocks):
    n, xs, ys, zs, ts = to_arrays(blocks)
    return _lib.validate_fort(n, xs, ys, zs, ts)


def evaluate(blocks, max_sieges=0, return_scores=False):
    n, xs, ys, zs, ts = to_arrays(blocks)
    if return_scores:
        ns = max_sieges if max_sieges > 0 else 1000
        scores = (ctypes.c_int * ns)()
        avg = _lib.eval_fort(n, xs, ys, zs, ts, max_sieges, scores)
        return avg, list(scores)
    else:
        return _lib.eval_fort(n, xs, ys, zs, ts, max_sieges, None)


def save_fort(blocks, path="fort.json"):
    out = {
        "blocks": [
            {
                "x": int(b[0]),
                "y": int(b[1]),
                "z": int(b[2]),
                "type": REV_TYPE[b[3]] if isinstance(b[3], int) else b[3],
            }
            for b in blocks
        ]
    }
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        json.dump(out, f, separators=(",", ":"))
    os.replace(tmp, path)


def total_cost(blocks):
    return sum(COST_MAP[b[3] if isinstance(b[3], int) else TYPE_MAP[b[3]]] for b in blocks)


if __name__ == "__main__":
    t0 = time.time()
    init_sieges(1000, 42)
    t1 = time.time()
    print(f"Initialized 1000 sieges in {t1 - t0:.3f}s")

    # Empty fort test
    avg = evaluate([], 1000)
    print(f"Empty fort score: {avg:.3f}")

    # Simple baseline: stone box at ring r=4 (x,y in 8..15 border) + core cap
    blocks = []
    # Core cap z=2..5
    for z in range(2, 6):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append((x, y, z, 2))
    # Ring at Chebyshev radius 4 around core: x in 8..15, y in 8..15, border
    for z in range(0, 5):
        for x in range(8, 16):
            for y in range(8, 16):
                if x in (8, 15) or y in (8, 15):
                    blocks.append((x, y, z, 2))

    err = validate(blocks)
    cost = total_cost(blocks)
    t2 = time.time()
    avg = evaluate(blocks, 1000)
    t3 = time.time()
    print(f"Baseline: n={len(blocks)} cost={cost} valid={err} avg={avg:.3f} eval_time={t3 - t2:.3f}s")
