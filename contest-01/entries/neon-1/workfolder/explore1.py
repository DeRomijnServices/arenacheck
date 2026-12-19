import time
import math
from sim import Simulator, save_fort

t0 = time.time()
sim = Simulator(nsieges=500, seed=101)
print(f"Generated 500 sieges in {time.time()-t0:.2f}s")

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def dist_to_core_xy(x, y):
    dx = 0 if x in (11, 12) else (11 - x if x < 11 else x - 12)
    dy = 0 if y in (11, 12) else (11 - y if y < 11 else y - 12)
    return math.hypot(dx, dy)

def make_shell(r_ground, r_z1, h_roof, mat_ground="stone", mat_z1="stone", mat_roof="stone",
               extra_roof_r=0, mat_outer_ground="stone"):
    blocks = []
    # z = 0
    for x in range(24):
        for y in range(24):
            if is_core(x, y, 0):
                continue
            d = dist_to_core_xy(x, y)
            if d <= r_ground + 1e-9:
                m = mat_ground if d <= 1.5 else mat_outer_ground
                blocks.append({"x": x, "y": y, "z": 0, "type": m})
    # z = 1
    for x in range(24):
        for y in range(24):
            if is_core(x, y, 1):
                continue
            d = dist_to_core_xy(x, y)
            if d <= r_z1 + 1e-9:
                blocks.append({"x": x, "y": y, "z": 1, "type": mat_z1})
    # z >= 2
    for z in range(2, 2 + h_roof):
        for x in range(24):
            for y in range(24):
                d = dist_to_core_xy(x, y)
                if d <= extra_roof_r + 1e-9:
                    blocks.append({"x": x, "y": y, "z": z, "type": mat_roof})

    # Sort for repair: bottom-up, closest to core first
    blocks.sort(key=lambda b: (b["z"], dist_to_core_xy(b["x"], b["y"])))
    return blocks

configs = [
    ("compact_stone_1", dict(r_ground=2.5, r_z1=1.5, h_roof=2, extra_roof_r=1.0)),
    ("compact_stone_2", dict(r_ground=3.2, r_z1=1.5, h_roof=2, extra_roof_r=1.0)),
    ("compact_stone_3", dict(r_ground=4.2, r_z1=1.5, h_roof=2, extra_roof_r=1.0)),
    ("compact_stone_4", dict(r_ground=3.2, r_z1=1.5, h_roof=3, extra_roof_r=1.0)),
    ("compact_stone_5", dict(r_ground=3.2, r_z1=1.5, h_roof=2, extra_roof_r=1.5)),
    ("compact_stone_6", dict(r_ground=3.2, r_z1=1.5, h_roof=3, extra_roof_r=1.5)),
    ("tight_roof_only", dict(r_ground=3.2, r_z1=1.5, h_roof=3, extra_roof_r=0.0)),
    ("tight_iron_core", dict(r_ground=2.5, r_z1=1.0, h_roof=1, mat_ground="iron", mat_z1="stone", mat_roof="iron", extra_roof_r=0.0, mat_outer_ground="stone")),
    ("tight_wood_stone", dict(r_ground=3.5, r_z1=1.5, h_roof=2, mat_ground="stone", mat_z1="stone", mat_roof="stone", extra_roof_r=1.0, mat_outer_ground="wood")),
]

best = None
for name, kw in configs:
    b = make_shell(**kw)
    cost = sim.validate(b)
    if cost < 0:
        print(f"{name:20s}: INVALID ({cost})")
        continue
    t1 = time.time()
    avg, bd, rd = sim.evaluate(b)
    dt = (time.time() - t1) * 1000
    print(f"{name:20s}: cost={cost:4d} (res={1000-cost:4d}) n={len(b):3d} avg={avg:6.2f} (boulder={bd:3d}, ram={rd:3d}) [{dt:.1f}ms]")
    if best is None or avg > best[0]:
        best = (avg, name, b)

save_fort(best[2], "fort.json")
print(f"Saved best ({best[1]}, avg={best[0]:.2f}) to fort.json")
