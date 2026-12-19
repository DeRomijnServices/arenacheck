import math
import time
from sim import Simulator, save_fort

sim = Simulator(nsieges=500, seed=101)

def orbit_cells(d1, d2, z):
    """Return all (x, y, z) in the D4 symmetry orbit ((d1, d2), z)."""
    xs1 = [11, 12] if d1 == 0 else [11 - d1, 12 + d1]
    ys2 = [11, 12] if d2 == 0 else [11 - d2, 12 + d2]
    cells = set()
    for x in xs1:
        for y in ys2:
            if 0 <= x < 24 and 0 <= y < 24:
                cells.add((x, y, z))
    if d1 != d2:
        xs2 = [11, 12] if d2 == 0 else [11 - d2, 12 + d2]
        ys1 = [11, 12] if d1 == 0 else [11 - d1, 12 + d1]
        for x in xs2:
            for y in ys1:
                if 0 <= x < 24 and 0 <= y < 24:
                    cells.add((x, y, z))
    return sorted(cells)

def build_from_orbits(orbit_list):
    """orbit_list: list of ((d1, d2), z, type_str) in repair priority order."""
    blocks = []
    seen = set()
    for (d1, d2), z, t in orbit_list:
        for (x, y, zz) in orbit_cells(d1, d2, z):
            if (x, y, zz) not in seen:
                seen.add((x, y, zz))
                blocks.append({"x": x, "y": y, "z": zz, "type": t})
    return blocks

# Test several hand-crafted symmetric designs
designs = {}

# 1. Pure tight 20-cell iron bunker + stone shell + z=0 ram carpet
designs["iron_bunker_stone_shell"] = [
    ((0, 1), 0, "iron"),   # 8 cells = 112
    ((0, 0), 2, "iron"),   # 4 cells = 56
    ((0, 1), 1, "iron"),   # 8 cells = 112
    # outer stone at z=0
    ((1, 1), 0, "stone"),  # 4 = 12
    ((0, 2), 0, "stone"),  # 8 = 24
    ((1, 2), 0, "stone"),  # 8 = 24
    ((0, 3), 0, "stone"),  # 8 = 24
    ((1, 3), 0, "stone"),  # 8 = 24
    ((2, 2), 0, "stone"),  # 4 = 12
    ((0, 4), 0, "stone"),  # 8 = 24
    ((1, 4), 0, "stone"),  # 8 = 24
    ((2, 3), 0, "stone"),  # 8 = 24
    # stone at z=1
    ((1, 1), 1, "stone"),  # 4 = 12
    ((0, 2), 1, "stone"),  # 8 = 24
    # stone roof
    ((0, 0), 3, "stone"),  # 4 = 12
    ((0, 1), 2, "stone"),  # 8 = 24
]

# 2. Pure stone tight + huge repair reserve
designs["tight_stone_repair"] = [
    ((0, 1), 0, "stone"),
    ((0, 0), 2, "stone"),
    ((0, 1), 1, "stone"),
    ((1, 1), 0, "stone"),
    ((0, 2), 0, "stone"),
    ((1, 2), 0, "stone"),
    ((0, 3), 0, "stone"),
    ((1, 3), 0, "stone"),
    ((2, 2), 0, "stone"),
    ((0, 4), 0, "stone"),
    ((1, 4), 0, "stone"),
    ((2, 3), 0, "stone"),
    ((0, 5), 0, "stone"),
    ((1, 5), 0, "stone"),
    ((2, 4), 0, "stone"),
    ((3, 3), 0, "stone"),
    ((0, 0), 3, "stone"),
    ((0, 0), 4, "stone"),
    ((0, 1), 2, "stone"),
    ((1, 1), 1, "stone"),
    ((0, 2), 1, "stone"),
]

# 3. Iron inner + thick z=0 stone/wood + high stone roof
designs["iron_inner_deep_ram"] = [
    ((0, 1), 0, "iron"),   # 112
    ((0, 0), 2, "iron"),   # 56
    ((0, 1), 1, "iron"),   # 112
    ((0, 0), 3, "stone"),  # 12
    ((0, 0), 4, "stone"),  # 12
    ((0, 1), 2, "stone"),  # 24
    ((0, 2), 0, "stone"),  # 24
    ((1, 1), 0, "stone"),  # 12
    ((1, 2), 0, "stone"),  # 24
    ((0, 3), 0, "stone"),  # 24
    ((1, 3), 0, "stone"),  # 24
    ((2, 2), 0, "stone"),  # 12
    ((0, 4), 0, "stone"),  # 24
    ((1, 4), 0, "stone"),  # 24
    ((2, 3), 0, "stone"),  # 24
    ((0, 5), 0, "stone"),  # 24
    ((1, 5), 0, "stone"),  # 24
    ((2, 4), 0, "stone"),  # 24
    ((3, 3), 0, "stone"),  # 12
    ((0, 2), 1, "stone"),  # 24
    ((1, 1), 1, "stone"),  # 12
]

# 4. Super tight iron+stone, minimal footprint!
designs["ultra_tight_iron"] = [
    ((0, 1), 0, "iron"),   # 112
    ((0, 0), 2, "iron"),   # 56
    ((0, 1), 1, "iron"),   # 112
    ((0, 2), 0, "iron"),   # 112
    ((0, 0), 3, "iron"),   # 56
    ((0, 1), 2, "stone"),  # 24
    ((1, 1), 0, "stone"),  # 12
    ((1, 2), 0, "stone"),  # 24
    ((0, 3), 0, "stone"),  # 24
    ((1, 3), 0, "stone"),  # 24
    ((2, 2), 0, "stone"),  # 12
    ((0, 4), 0, "stone"),  # 24
    ((0, 2), 1, "stone"),  # 24
    ((0, 0), 4, "stone"),  # 12
]

# 5. Pure iron tightest shell + huge reserve
designs["pure_iron_tight"] = [
    ((0, 1), 0, "iron"),   # 112
    ((0, 0), 2, "iron"),   # 56
    ((0, 1), 1, "iron"),   # 112
    ((0, 2), 0, "iron"),   # 112
    ((0, 0), 3, "iron"),   # 56
    ((1, 1), 0, "iron"),   # 56
    ((0, 1), 2, "iron"),   # 112
    ((0, 2), 1, "iron"),   # 112
]

for name, orbs in designs.items():
    b = build_from_orbits(orbs)
    cost = sim.validate(b)
    if cost < 0:
        print(f"{name:25s}: INVALID ({cost})")
        continue
    avg, bd, rd = sim.evaluate(b)
    print(f"{name:25s}: cost={cost:4d} (res={1000-cost:4d}) n={len(b):3d} avg={avg:6.2f} (boulder={bd:3d}, ram={rd:3d})")
