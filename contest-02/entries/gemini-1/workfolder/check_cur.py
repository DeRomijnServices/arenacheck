import json
import ctypes
import sim_lib

with open("fort.json") as f:
    d = json.load(f)["blocks"]
blocks = [(b["x"], b["y"], b["z"], b["type"]) for b in d]

sim_lib._lib.diagnose_fort.argtypes = [
    ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.c_int,
]
sim_lib._lib.diagnose_fort.restype = None
sim_lib.init_sieges(500, 42)
print("Valid:", sim_lib.validate(blocks), "Cost:", sim_lib.total_cost(blocks), "Blocks:", len(blocks))
n, xs, ys, zs, ts = sim_lib.to_arrays(blocks)
sim_lib._lib.diagnose_fort(n, xs, ys, zs, ts, 500)
