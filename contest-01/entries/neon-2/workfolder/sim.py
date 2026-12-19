import ctypes
import json
import time

lib = ctypes.CDLL("./libsim.so")
lib.eval_fort_raw.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.c_uint64,
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
]
lib.eval_fort_raw.restype = ctypes.c_double

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
COST_MAP = {"wood": 1, "stone": 3, "iron": 14}

def eval_blocks(blocks, n_sieges=500, seed=12345):
    n = len(blocks)
    xs = (ctypes.c_int * n)(*[b["x"] for b in blocks])
    ys = (ctypes.c_int * n)(*[b["y"] for b in blocks])
    zs = (ctypes.c_int * n)(*[b["z"] for b in blocks])
    ts = (ctypes.c_int * n)(*[TYPE_MAP[b["type"]] for b in blocks])
    se = ctypes.c_double()
    ram_f = ctypes.c_double()
    coins = ctypes.c_double()
    col = ctypes.c_double()
    burn = ctypes.c_double()
    mean = lib.eval_fort_raw(
        n, xs, ys, zs, ts, n_sieges, seed,
        ctypes.byref(se), ctypes.byref(ram_f), ctypes.byref(coins),
        ctypes.byref(col), ctypes.byref(burn)
    )
    return {
        "mean": mean,
        "se": se.value,
        "ram_death_frac": ram_f.value,
        "avg_coins_left": coins.value,
        "avg_collapsed": col.value,
        "avg_burned": burn.value,
        "cost": sum(COST_MAP[b["type"]] for b in blocks),
    }

def save_fort(blocks, path="fort.json"):
    with open(path, "w") as f:
        json.dump({"blocks": blocks}, f)

if __name__ == "__main__":
    with open("fort.json") as f:
        blocks = json.load(f)["blocks"]
    t0 = time.time()
    res = eval_blocks(blocks, n_sieges=2000)
    dt = time.time() - t0
    print(f"2000 sieges in {dt:.3f}s ({2000/dt:.0f} sieges/s)")
    print(res)
