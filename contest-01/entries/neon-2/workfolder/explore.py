import math
from sim import eval_blocks, save_fort

def make_fort(z0_rings, z0_types, shell_r, shell_h, shell_type="stone", roof_h=2, roof_type="stone",
              inner_z0_type=None, z0_shape="circle", roof_overhang=0):
    """
    Build a parameterized fort:
    - Core is x in [11,12], y in [11,12], z in [0,1].
    - z=0 anti-ram field: radius up to z0_rings (distance from core center (11.5, 11.5) or Chebyshev).
    - Upper shell around core: z=1..shell_h-1 within Chebyshev radius shell_r from core.
    - Roof directly over core (and optional overhang): z=2..2+roof_h-1.
    """
    grid = {}  # (x,y,z) -> type

    # 1. z=0 anti-ram field
    for x in range(24):
        for y in range(24):
            if 11 <= x <= 12 and 11 <= y <= 12:
                continue
            dx = max(0, 11 - x, x - 12)
            dy = max(0, 11 - y, y - 12)
            if z0_shape == "circle":
                dist = math.hypot(dx, dy)
            elif z0_shape == "oct":
                dist = max(dx, dy) + 0.4 * min(dx, dy)
            else:
                dist = max(dx, dy)
            if dist <= z0_rings + 1e-9:
                # Choose type by ring
                r_idx = int(math.ceil(dist)) - 1
                if r_idx < 0: r_idx = 0
                if r_idx < len(z0_types):
                    t = z0_types[r_idx]
                else:
                    t = z0_types[-1]
                if t:
                    grid[(x, y, 0)] = t

    # 2. Shell around core for z=1..shell_h-1
    for z in range(1, shell_h):
        for x in range(11 - shell_r, 13 + shell_r):
            for y in range(11 - shell_r, 13 + shell_r):
                if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                    continue
                if z == 2 and 11 <= x <= 12 and 11 <= y <= 12:
                    continue  # handled by roof
                dx = max(0, 11 - x, x - 12)
                dy = max(0, 11 - y, y - 12)
                if math.hypot(dx, dy) <= shell_r + 0.45:
                    if (x, y, z) not in grid:
                        grid[(x, y, z)] = shell_type

    # 3. Roof directly over core (z=2..2+roof_h-1)
    for z in range(2, 2 + roof_h):
        for x in range(11 - roof_overhang, 13 + roof_overhang):
            for y in range(11 - roof_overhang, 13 + roof_overhang):
                if (x, y, z) not in grid:
                    grid[(x, y, z)] = roof_type

    if inner_z0_type:
        for x in range(10, 14):
            for y in range(10, 14):
                if 11 <= x <= 12 and 11 <= y <= 12:
                    continue
                grid[(x, y, 0)] = inner_z0_type

    # Order blocks for repair: core roof first (z=2..), then inner to outer, bottom to top
    def sort_key(item):
        (x, y, z), t = item
        dx = max(0, 11 - x, x - 12)
        dy = max(0, 11 - y, y - 12)
        dist = math.hypot(dx, dy)
        # Ensure z is always ascending for same (x,y)
        return (round(dist, 2), z, x, y)

    blocks = [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in sorted(grid.items(), key=sort_key)]
    return blocks

configs = [
    ("2-ring iron z0 + 1-shell stone + 2-roof stone", dict(z0_rings=2, z0_types=["iron", "iron"], shell_r=1, shell_h=2, roof_h=2)),
    ("1-iron 3-stone z0 + 1-shell stone + 2-roof stone", dict(z0_rings=4, z0_types=["iron", "stone", "stone", "stone"], shell_r=1, shell_h=2, roof_h=2)),
    ("5-stone z0 + 1-shell stone + 2-roof stone", dict(z0_rings=5, z0_types=["stone"]*5, shell_r=1, shell_h=2, roof_h=2)),
    ("6-stone z0 + 1-shell stone + 2-roof stone", dict(z0_rings=6, z0_types=["stone"]*6, shell_r=1, shell_h=2, roof_h=2)),
    ("7-stone z0 + 1-shell stone + 2-roof stone", dict(z0_rings=7, z0_types=["stone"]*7, shell_r=1, shell_h=2, roof_h=2)),
    ("1-iron 4-stone z0 + 1-shell stone + 3-roof stone", dict(z0_rings=5, z0_types=["iron", "stone", "stone", "stone", "stone"], shell_r=1, shell_h=3, roof_h=3)),
    ("2-iron 2-stone z0 + 1-shell stone + 3-roof stone", dict(z0_rings=4, z0_types=["iron", "iron", "stone", "stone"], shell_r=1, shell_h=3, roof_h=3)),
    ("1-iron 5-stone z0 + 2-shell stone + 3-roof stone", dict(z0_rings=6, z0_types=["iron"] + ["stone"]*5, shell_r=2, shell_h=3, roof_h=3)),
    ("1-iron 3-stone z0 + 1-shell iron + 2-roof iron", dict(z0_rings=4, z0_types=["iron", "stone", "stone", "stone"], shell_r=1, shell_h=2, shell_type="iron", roof_h=2, roof_type="iron")),
    ("2-iron 1-stone z0 + 1-shell stone + 2-roof iron", dict(z0_rings=3, z0_types=["iron", "iron", "stone"], shell_r=1, shell_h=2, shell_type="stone", roof_h=2, roof_type="iron")),
]

for name, kw in configs:
    b = make_fort(**kw)
    res = eval_blocks(b, n_sieges=400)
    print(f"{res['mean']:6.2f} ±{res['se']:.2f} | cost={res['cost']:4d} | ramD={res['ram_death_frac']:.2f} | coinsLeft={res['avg_coins_left']:5.1f} | {name}")
