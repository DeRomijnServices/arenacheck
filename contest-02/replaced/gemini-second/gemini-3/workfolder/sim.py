import ctypes
import json
import os
import subprocess
import numpy as np

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
INV_TYPE_MAP = {1: "wood", 2: "stone", 3: "iron"}
COST_MAP = {1: 1, 2: 3, 3: 14}
ERR_MSG = {
    0: "OK",
    1: "Block outside grid",
    2: "Block inside core",
    3: "Block on forbidden ground around core (z=0, 9..14 x 9..14)",
    4: "Duplicate block on same cell",
    5: "Unknown block type",
    6: "Over budget (>1000)",
    7: "Block without support",
}


class BlockSpec(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("z", ctypes.c_int),
        ("type", ctypes.c_int),
    ]


class SimStats(ctypes.Structure):
    _fields_ = [
        ("mean_score", ctypes.c_double),
        ("std_err", ctypes.c_double),
        ("mean_boulder_core_dmg", ctypes.c_double),
        ("mean_ram_core_dmg", ctypes.c_double),
        ("mean_coins_left", ctypes.c_double),
        ("mean_collapsed_blocks", ctypes.c_double),
        ("mean_burned_blocks", ctypes.c_double),
    ]


def load_lib():
    src = "sim.c"
    lib_path = "./libsim.dylib"
    if not os.path.exists(lib_path) or os.path.getmtime(src) > os.path.getmtime(lib_path):
        subprocess.check_call(["xcrun", "clang", "-O3", "-shared", "-fPIC", src, "-o", lib_path])
    lib = ctypes.CDLL(lib_path)
    lib.validate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
    lib.validate_fort.restype = ctypes.c_int
    lib.simulate_many.argtypes = [
        ctypes.POINTER(BlockSpec),
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_uint64,
        ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(SimStats),
    ]
    lib.simulate_many.restype = None
    lib.compute_threat_heatmap.argtypes = [
        ctypes.c_int,
        ctypes.c_uint64,
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
        ctypes.POINTER(ctypes.c_double),
    ]
    lib.compute_threat_heatmap.restype = None
    return lib


LIB = load_lib()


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
    code = LIB.validate_fort(arr, n, ctypes.byref(cost))
    return code, ERR_MSG.get(code, f"Error {code}"), cost.value


def eval_fort(blocks, n_sieges=500, seed=42, return_scores=False):
    arr, n = to_c_blocks(blocks)
    stats = SimStats()
    scores_arr = (ctypes.c_int * n_sieges)() if return_scores else None
    LIB.simulate_many(arr, n, n_sieges, ctypes.c_uint64(seed), scores_arr, ctypes.byref(stats))
    if return_scores:
        return stats, np.ctypeslib.as_array(scores_arr).copy()
    return stats


def save_fort(blocks, path="fort.json"):
    code, msg, cost = validate(blocks)
    if code != 0:
        raise ValueError(f"Invalid fort: {msg} (cost={cost})")
    out = {
        "blocks": [
            {
                "x": int(b["x"]),
                "y": int(b["y"]),
                "z": int(b["z"]),
                "type": b["type"] if isinstance(b["type"], str) else INV_TYPE_MAP[b["type"]],
            }
            for b in blocks
        ]
    }
    with open(path, "w") as f:
        json.dump(out, f)
    return cost


if __name__ == "__main__":
    import time
    t0 = time.time()
    bc = np.zeros((10, 24, 24), dtype=np.float64)
    bw = np.zeros((10, 24, 24), dtype=np.float64)
    rc = np.zeros((10, 24, 24), dtype=np.float64)
    fh = np.zeros((10, 24, 24), dtype=np.float64)
    LIB.compute_threat_heatmap(
        400,
        12345,
        bc.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        bw.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        rc.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
        fh.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
    )
    print(f"Heatmap computed in {time.time() - t0:.3f}s")
    for z in range(6):
        tot_c = bc[z].sum() + rc[z].sum()
        tot_w = bw[z].sum()
        print(f"z={z}: core_threat={tot_c/400:.0f}, waste={tot_w/400:.0f}")
    print("\nTop efficiency cells near core (z=0..4):")
    cells = []
    for z in range(10):
        for y in range(24):
            for x in range(24):
                if (x in (11, 12) and y in (11, 12) and z in (0, 1)):
                    continue
                if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                    continue
                c_dmg = (bc[z, y, x] + rc[z, y, x]) / 400.0
                w_dmg = bw[z, y, x] / 400.0
                if c_dmg > 50:
                    eff = c_dmg / (c_dmg + w_dmg + 1e-9)
                    cells.append((c_dmg, eff, w_dmg, x, y, z))
    cells.sort(reverse=True)
    for c_dmg, eff, w_dmg, x, y, z in cells[:30]:
        print(f"  ({x:2d},{y:2d},{z}) core_dmg={c_dmg:7.1f}  waste={w_dmg:7.1f}  eff={eff*100:5.1f}%")
