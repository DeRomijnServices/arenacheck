import ctypes
import json
import time

lib = ctypes.CDLL("./libsim.dylib")

class BlockSpec(ctypes.Structure):
    _fields_ = [("x", ctypes.c_int), ("y", ctypes.c_int), ("z", ctypes.c_int), ("type", ctypes.c_int)]

lib.generate_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.generate_sieges.restype = ctypes.c_void_p

lib.free_sieges.argtypes = [ctypes.c_void_p]
lib.free_sieges.restype = None

lib.evaluate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_double)]
lib.evaluate_fort.restype = ctypes.c_double

lib.analyze_trajectories.argtypes = [
    ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
]
lib.analyze_trajectories.restype = None

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
INV_TYPE = {1: "wood", 2: "stone", 3: "iron"}
COST = {1: 1, 2: 3, 3: 14}

def to_c_blocks(blocks):
    arr = (BlockSpec * len(blocks))()
    for i, b in enumerate(blocks):
        t = b["type"] if isinstance(b["type"], int) else TYPE_MAP[b["type"]]
        arr[i] = BlockSpec(b["x"], b["y"], b["z"], t)
    return arr

def save_fort(blocks, path="fort.json"):
    out = {"blocks": [
        {"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]),
         "type": INV_TYPE[b["type"]] if isinstance(b["type"], int) else b["type"]}
        for b in blocks
    ]}
    with open(path, "w") as f:
        json.dump(out, f)

def eval_blocks(blocks, sieges, nsieges):
    arr = to_c_blocks(blocks)
    se = ctypes.c_double(0.0)
    mean = lib.evaluate_fort(arr, len(blocks), sieges, nsieges, ctypes.byref(se))
    return mean, se.value

if __name__ == "__main__":
    t0 = time.time()
    NS = 1000
    sieges = lib.generate_sieges(NS, 123456789)
    print(f"Generated {NS} sieges in {time.time() - t0:.3f}s")

    # Quick baseline: compact stone shell around core (x in 10..13, y in 10..13, z in 0..2 + core roof z=2..3)
    # Wait: let's test several initial budgets and shell sizes right now!
    for radius, zmax, roof_z, mat in [
        (1, 2, 3, "stone"),
        (2, 2, 4, "stone"),
        (2, 3, 4, "stone"),
        (3, 3, 5, "stone"),
    ]:
        blocks = []
        # Inner to outer, bottom to top!
        coords = []
        for x in range(11 - radius, 13 + radius):
            for y in range(11 - radius, 13 + radius):
                dist_core = max(0, 11 - x, x - 12) + max(0, 11 - y, y - 12)
                for z in range(0, roof_z + 1):
                    if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                        continue
                    if dist_core == 0 and z <= roof_z:
                        coords.append((dist_core, z, x, y))
                    elif dist_core > 0 and z <= zmax:
                        coords.append((dist_core, z, x, y))
        # Sort by z first? Wait: if sorted by (dist_core, z), every column still has z=0 before z=1 before z=2!
        coords.sort(key=lambda item: (item[0], item[1], item[2], item[3]))
        for _, z, x, y in coords:
            blocks.append({"x": x, "y": y, "z": z, "type": mat})
        cost = sum(COST[TYPE_MAP[b["type"]]] for b in blocks)
        if cost <= 1000:
            t1 = time.time()
            mean, se = eval_blocks(blocks, sieges, NS)
            dt = time.time() - t1
            print(f"r={radius} zmax={zmax} roof={roof_z} mat={mat}: n={len(blocks)} cost={cost} -> {mean:.3f} +- {se:.3f} ({dt:.3f}s)")

    # Save r=2, zmax=2, roof=4 stone as initial safe baseline fort.json
    blocks = []
    coords = []
    for x in range(9, 15):
        for y in range(9, 15):
            dist_core = max(0, 11 - x, x - 12) + max(0, 11 - y, y - 12)
            for z in range(0, 5):
                if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                    continue
                if (dist_core == 0 and z <= 4) or (dist_core > 0 and z <= 2):
                    coords.append((dist_core, z, x, y))
    coords.sort()
    for _, z, x, y in coords:
        blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    save_fort(blocks)
    print("Saved baseline fort.json, blocks=", len(blocks), "cost=", len(blocks)*3)
