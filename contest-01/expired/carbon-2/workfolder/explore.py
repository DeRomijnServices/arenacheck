"""Fast multi-core architecture exploration for Fort Contest."""
import json
import math
from concurrent.futures import ProcessPoolExecutor
import sim

SIEGES_100 = None

def init_worker():
    global SIEGES_100
    SIEGES_100 = sim.generate_sieges(100, base_seed=1000)

def eval_design(item):
    name, blocks = item
    data = {"blocks": blocks}
    ok, msg, parsed, cost = sim.validate_fort(data)
    if not ok:
        return name, -1.0, 0.0, cost, len(blocks), msg
    scores = [sim.simulate_one_siege(parsed, cost, s) for s in SIEGES_100]
    mean = sum(scores) / len(scores)
    se = math.sqrt(sum((x - mean) ** 2 for x in scores) / (len(scores) * (len(scores) - 1)))
    return name, mean, se, cost, len(blocks), f"min={min(scores)},p10={sorted(scores)[10]},med={sorted(scores)[50]},max={max(scores)}"


def lp_dist(x, y, p):
    dx = abs(x - 11.5)
    dy = abs(y - 11.5)
    if p == 1:
        return dx + dy
    elif p == 99:
        return max(dx, dy)
    return (dx ** p + dy ** p) ** (1.0 / p)


def make_dome(p_norm, layer_radii, mat_mode="stone", ram_M=0, ram_mat="wood", iron_core_ring=False):
    """
    layer_radii: list of max lp_dist for z = 0, 1, 2, ...
    mat_mode:
      - 'stone': all stone
      - 'checker_inner': outer shell stone, interior 3D checkerboard wood/stone
      - 'wood_inner': outer shell stone (thickness 1), interior all wood
    ram_M: Manhattan radius |x-11.5|+|y-11.5| <= ram_M at z=0
    ram_mat: 'wood', 'stone', 'checker_wood'
    """
    grid = {}  # (x,y,z) -> type

    # 1. Build dome layers
    max_z = len(layer_radii) - 1
    dome_cells = set()
    for z, r in enumerate(layer_radii):
        if r <= 0:
            continue
        for x in range(24):
            for y in range(24):
                if sim.is_core(x, y, z):
                    continue
                if lp_dist(x, y, p_norm) <= r + 1e-9:
                    dome_cells.add((x, y, z))

    for (x, y, z) in dome_cells:
        if mat_mode == "stone":
            grid[(x, y, z)] = "stone"
        else:
            # Check if exposed to air outside dome (above or sideways; ground/core is not air)
            exposed = False
            for dx, dy, dz in ((1,0,0), (-1,0,0), (0,1,0), (0,-1,0), (0,0,1)):
                nx, ny, nz = x + dx, y + dy, z + dz
                if not (0 <= nx < 24 and 0 <= ny < 24 and 0 <= nz < 10):
                    exposed = True
                    break
                if not sim.is_core(nx, ny, nz) and (nx, ny, nz) not in dome_cells:
                    exposed = True
                    break
            if exposed:
                grid[(x, y, z)] = "stone"
            else:
                if mat_mode == "checker_inner":
                    grid[(x, y, z)] = "wood" if (x + y + z) % 2 == 0 else "stone"
                elif mat_mode == "checker_inner_morewood":
                    # Only 1 in 3 stone? No, 3D checkerboard guarantees 0 face neighbors are wood!
                    # What if each wood cluster has at most 2 wood blocks (e.g. (x+y)%2 == 0 across z)?
                    grid[(x, y, z)] = "wood" if (x + y) % 2 == 0 else "stone"
                elif mat_mode == "wood_inner":
                    grid[(x, y, z)] = "wood"

    if iron_core_ring:
        # Immediate neighbors of core at z=0,1,2
        for z in (0, 1, 2):
            for x in range(10, 14):
                for y in range(10, 14):
                    if sim.is_core(x, y, z):
                        continue
                    if max(abs(x - 11.5), abs(y - 11.5)) <= 1.5 and (z < 2 or max(abs(x-11.5), abs(y-11.5)) <= 0.5):
                        if (x, y, z) in grid:
                            grid[(x, y, z)] = "iron"

    # 2. Add z=0 ram shield outside dome
    if ram_M > 0:
        for x in range(1, 23):
            for y in range(1, 23):
                if sim.is_core(x, y, 0) or (x, y, 0) in grid:
                    continue
                m = abs(x - 11.5) + abs(y - 11.5)
                if m <= ram_M + 1e-9:
                    if ram_mat == "wood":
                        grid[(x, y, 0)] = "wood"
                    elif ram_mat == "stone":
                        grid[(x, y, 0)] = "stone"
                    elif ram_mat == "checker_wood":
                        if (x + y) % 2 == 0:
                            grid[(x, y, 0)] = "wood"
                    elif ram_mat == "rings_wood":
                        # Alternate Manhattan rings: M = 5, 7, 9, 11 (note: x+y parity IS M parity in each quadrant!)
                        if int(round(m)) % 2 == 1:
                            grid[(x, y, 0)] = "wood"

    # Order blocks: inner columns first (by Euclidean distance to (11.5, 11.5)), z ascending within each column!
    def sort_key(item):
        (x, y, z), t = item
        # Priority: core roof (z=2..3 above core) & immediate core neighbors first, then radially outward, always z ascending!
        r2 = (x - 11.5) ** 2 + (y - 11.5) ** 2
        # Note: as long as (x, y, z-1) has same r2 as (x, y, z), sorting by (r2, z) guarantees z-1 comes BEFORE z!
        return (round(r2, 4), z, x, y)

    ordered = sorted(grid.items(), key=sort_key)
    return [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in ordered]


if __name__ == "__main__":
    designs = []

    # Sweep dome shapes, norms, thicknesses, material modes, and ram fields
    radii_presets = {
        "tight3":  [3.6, 3.6, 3.2, 2.6, 1.8],
        "med4":    [4.6, 4.6, 4.2, 3.6, 2.8, 1.8],
        "tall4":   [4.6, 4.6, 4.2, 3.8, 3.2, 2.5, 1.6],
        "wide5":   [5.6, 5.6, 5.2, 4.5, 3.6, 2.6, 1.6],
        "cone5":   [5.6, 5.0, 4.4, 3.8, 3.0, 2.2],
        "steep":   [3.8, 3.8, 3.6, 3.4, 3.0, 2.5, 1.8],
        "ultra_t": [2.8, 2.8, 2.6, 2.2, 1.6],
    }

    for rname, rads in radii_presets.items():
        for p in (1, 1.5, 2, 99):
            # Scale radii for L1 norm since L1 >= L2 >= Linf
            scale = 1.35 if p == 1 else (1.12 if p == 1.5 else (1.0 if p == 2 else 0.85))
            srads = [round(r * scale, 2) for r in rads]
            for mat in ("stone", "checker_inner", "wood_inner"):
                for ram_M, ram_mat in ((0, "wood"), (9, "wood"), (11, "wood"), (11, "checker_wood"), (8, "stone")):
                    b = make_dome(p, srads, mat_mode=mat, ram_M=ram_M, ram_mat=ram_mat)
                    cost = sum(sim.COSTS[x["type"]] for x in b)
                    if cost <= 1000:
                        designs.append((f"{rname}_p{p}_{mat}_ram{ram_M}{ram_mat[:2]}", b))

    # Also test iron inner core ring variants
    for rname in ("tight3", "med4", "steep"):
        for p in (1.5, 2):
            scale = 1.12 if p == 1.5 else 1.0
            srads = [round(r * scale, 2) for r in radii_presets[rname]]
            for ram_M in (9, 11):
                b = make_dome(p, srads, mat_mode="checker_inner", ram_M=ram_M, ram_mat="wood", iron_core_ring=True)
                cost = sum(sim.COSTS[x["type"]] for x in b)
                if cost <= 1000:
                    designs.append((f"IRON_{rname}_p{p}_ram{ram_M}", b))

    print(f"Evaluating {len(designs)} candidate designs across 100 sieges...")
    with ProcessPoolExecutor(max_workers=10, initializer=init_worker) as ex:
        results = list(ex.map(eval_design, designs))

    results.sort(key=lambda x: x[1], reverse=True)
    print("\nTop 25 designs:")
    for name, mean, se, cost, nb, info in results[:25]:
        print(f"  {mean:6.2f} +/- {se:.2f} | cost={cost:4d} (rep={1000-cost:3d}) | blk={nb:3d} | {name:38s} | {info}")
    print("\nBottom 5 valid designs:")
    valid_res = [r for r in results if r[1] >= 0]
    for name, mean, se, cost, nb, info in valid_res[-5:]:
        print(f"  {mean:6.2f} +/- {se:.2f} | cost={cost:4d} (rep={1000-cost:3d}) | blk={nb:3d} | {name:38s} | {info}")
