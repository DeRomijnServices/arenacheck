import ctypes
import os
import subprocess
from sim import generate_siege, simulate_siege, prep_blocks, validate_fort, COST, HP

if not os.path.exists("libfastsim.dylib") or os.path.getmtime("fastsim.c") > os.path.getmtime("libfastsim.dylib"):
    subprocess.check_call(["clang", "-O3", "-shared", "-fPIC", "-o", "libfastsim.dylib", "fastsim.c"])

lib = ctypes.CDLL("./libfastsim.dylib")


class Shot(ctypes.Structure):
    _fields_ = [
        ("kind", ctypes.c_int),
        ("dmg", ctypes.c_int),
        ("start", ctypes.c_int),
        ("len", ctypes.c_int),
    ]


lib.eval_fort_c.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_uint8),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int16),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(Shot),
    ctypes.POINTER(ctypes.c_int16),
    ctypes.POINTER(ctypes.c_int),
]
lib.eval_fort_c.restype = ctypes.c_double

TYPE_CODE = {"wood": 1, "stone": 2, "iron": 3}


class FastEvaluator:
    def __init__(self, sieges):
        self.n_sieges = len(sieges)
        wave_offsets = [0]
        shots_list = []
        flat_paths = []
        for s in sieges:
            for w in s:
                for kind, dmg, path in w:
                    st = len(flat_paths)
                    for x, y, z in path:
                        flat_paths.append((z * 24 + y) * 24 + x)
                    shots_list.append(Shot(1 if kind == "F" else 0, dmg, st, len(path)))
                wave_offsets.append(len(shots_list))

        self.c_wave_offsets = (ctypes.c_int * len(wave_offsets))(*wave_offsets)
        self.c_shots = (Shot * len(shots_list))(*shots_list)
        self.c_flat_paths = (ctypes.c_int16 * len(flat_paths))(*flat_paths)
        self.c_out = (ctypes.c_int * self.n_sieges)()

    def eval_blocks(self, ordered_blocks, return_scores=False):
        # ordered_blocks: list of (x, y, z, type_str)
        n = len(ordered_blocks)
        cells = (ctypes.c_int * n)()
        types = (ctypes.c_uint8 * n)()
        costs = (ctypes.c_int * n)()
        hps = (ctypes.c_int16 * n)()
        for i, (x, y, z, t) in enumerate(ordered_blocks):
            cells[i] = (z * 24 + y) * 24 + x
            types[i] = TYPE_CODE[t]
            costs[i] = COST[t]
            hps[i] = HP[t]
        avg = lib.eval_fort_c(
            n, cells, types, costs, hps,
            self.n_sieges, self.c_wave_offsets, self.c_shots, self.c_flat_paths,
            self.c_out if return_scores else None
        )
        if return_scores:
            return avg, [self.c_out[i] for i in range(self.n_sieges)]
        return avg


if __name__ == "__main__":
    import json, time
    sieges = [generate_siege(6000 + i) for i in range(100)]
    fe = FastEvaluator(sieges)
    fort = json.load(open("fort.json"))
    ob = [(b["x"], b["y"], b["z"], b["type"]) for b in fort["blocks"]]
    t0 = time.time()
    for _ in range(100):
        avg_c, scores_c = fe.eval_blocks(ob, return_scores=True)
    t1 = time.time()
    pb = prep_blocks(fort)
    scores_py = [simulate_siege(pb, s) for s in sieges]
    assert scores_c == scores_py, f"Mismatch! {scores_c[:10]} vs {scores_py[:10]}"
    print(f"EXACT 100/100 MATCH! avg={avg_c:.3f}, 100 evals x 100 sieges took {t1-t0:.3f}s ({(t1-t0)*10:.2f} ms per 100-siege eval!)")
