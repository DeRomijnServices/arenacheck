import ctypes
import json
import os

_lib = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.dylib"))

_lib.validate_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
_lib.validate_fort.restype = ctypes.c_int

_lib.simulate_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.c_uint64,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
_lib.simulate_fort.restype = ctypes.c_double

TYPE_TO_INT = {"wood": 1, "stone": 2, "iron": 3}
INT_TO_TYPE = {1: "wood", 2: "stone", 3: "iron"}
ERR_NAMES = {
    0: "ok",
    1: "outside grid",
    2: "unknown type",
    3: "inside core",
    4: "ground exclusion (9..14 x 9..14 at z=0)",
    5: "duplicate cell",
    6: "over budget",
    7: "unsupported block",
}


def pack_blocks(blocks):
    n = len(blocks)
    Arr = ctypes.c_int * max(n, 1)
    xs = Arr()
    ys = Arr()
    zs = Arr()
    ts = Arr()
    for i, b in enumerate(blocks):
        if isinstance(b, dict):
            xs[i] = b["x"]
            ys[i] = b["y"]
            zs[i] = b["z"]
            t = b["type"]
            ts[i] = TYPE_TO_INT[t] if isinstance(t, str) else t
        else:
            xs[i], ys[i], zs[i], t = b
            ts[i] = TYPE_TO_INT[t] if isinstance(t, str) else t
    return n, xs, ys, zs, ts


def validate(blocks):
    n, xs, ys, zs, ts = pack_blocks(blocks)
    cost = ctypes.c_int(0)
    err = _lib.validate_fort(n, xs, ys, zs, ts, ctypes.byref(cost))
    return err, ERR_NAMES.get(err, f"err {err}"), cost.value


def evaluate(blocks, num_sieges=1000, seed=42, return_details=False):
    n, xs, ys, zs, ts = pack_blocks(blocks)
    scores_arr = (ctypes.c_int * num_sieges)() if return_details else None
    ram_deaths = ctypes.c_int(0)
    avg = _lib.simulate_fort(
        n, xs, ys, zs, ts, num_sieges, ctypes.c_uint64(seed),
        scores_arr, ctypes.byref(ram_deaths)
    )
    if return_details:
        return avg, list(scores_arr), ram_deaths.value
    return avg


def save_fort(blocks, path="fort.json"):
    err, msg, cost = validate(blocks)
    if err != 0:
        raise ValueError(f"Invalid fort: {msg} (cost={cost})")
    out = {
        "blocks": [
            {
                "x": b["x"] if isinstance(b, dict) else b[0],
                "y": b["y"] if isinstance(b, dict) else b[1],
                "z": b["z"] if isinstance(b, dict) else b[2],
                "type": b["type"] if isinstance(b, dict) else (INT_TO_TYPE[b[3]] if isinstance(b[3], int) else b[3]),
            }
            for b in blocks
        ]
    }
    with open(path, "w") as f:
        json.dump(out, f)
    return cost
