from sim_py import Simulator, is_core, save_fort
import math

sim = Simulator(1000, seed=101)

def cheb_r(x, y):
    return int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5)

def euclid_r(x, y):
    return math.hypot(x - 11.5, y - 11.5)

# Test 1: Tight stone dome + z=0 ram carpet (wood checkerboard vs stone vs wood rings)
def make_fort(
    dome_fn,
    ground_fn,
    repair_order="inner_first"
):
    cell_map = {}
    # Ground first or dome overrides ground
    for x in range(24):
        for y in range(24):
            if is_core(x, y, 0): continue
            t = ground_fn(x, y)
            if t:
                cell_map[(x, y, 0)] = t
    for x in range(24):
        for y in range(24):
            for z in range(10):
                if is_core(x, y, z): continue
                t = dome_fn(x, y, z)
                if t:
                    cell_map[(x, y, z)] = t

    blocks = [(x, y, z, t) for (x, y, z), t in cell_map.items()]
    if repair_order == "inner_first":
        # Note: for vertical support during repair, at fixed (x,y), z must be ascending!
        # Sorting by (euclid_r(x,y), z) guarantees (x,y,z-1) always appears BEFORE (x,y,z)!
        blocks.sort(key=lambda b: (euclid_r(b[0], b[1]), b[2]))
    elif repair_order == "z_first":
        blocks.sort(key=lambda b: (b[2], euclid_r(b[0], b[1])))
    elif repair_order == "dome_then_ground":
        # Dome inner-out (with its z=0 supports!), then outer ground inner-out
        blocks.sort(key=lambda b: (0 if cheb_r(b[0], b[1]) <= 3 else 1, euclid_r(b[0], b[1]), b[2]))

    cost = sum({1:1, 2:3, 3:14}[b[3]] for b in blocks)
    return blocks, cost

configs = []

# Config A: Stone shell r<=3, z<=3 + z=0 stone out to r=10
for max_z in [3, 4]:
    for dome_r in [2.6, 3.2, 3.8]:
        for g_mode in ["none", "checker_wood", "all_wood_gap_rings", "stone_r8", "checker_wood_plus_stone_r5"]:
            def dome_fn(x, y, z, dr=dome_r, mz=max_z):
                r = euclid_r(x, y)
                # ellipsoid around (11.5, 11.5, 1.0)
                if (r / dr) ** 2 + (max(0, z - 1.0) / mz) ** 2 <= 1.0:
                    return 2 # stone
                return 0
            def ground_fn(x, y, gm=g_mode):
                cr = cheb_r(x, y)
                if gm == "none": return 0
                if gm == "checker_wood":
                    return 1 if (x + y) % 2 == 0 else 0
                if gm == "all_wood_gap_rings":
                    # Rings at cr = 4, 6, 8, 10, 12? Wait: in a ring, blocks share faces (8 burn)!
                    # What about 1x2 or isolated? Let's test!
                    return 1 if cr % 2 == 0 else 0
                if gm == "stone_r8":
                    return 2 if cr <= 8 else 0
                if gm == "checker_wood_plus_stone_r5":
                    if cr <= 5: return 2
                    return 1 if (x + y) % 2 == 0 else 0
                return 0
            blocks, cost = make_fort(dome_fn, ground_fn, "inner_first")
            if cost <= 1000:
                score = sim.eval_blocks(blocks)
                configs.append((score, cost, f"dr={dome_r} mz={max_z} gm={g_mode}", blocks))

configs.sort(key=lambda x: -x[0])
for sc, co, desc, _ in configs[:15]:
    print(f"score={sc:6.3f} | cost={co:4d} (rep={1000-co:4d}) | {desc}")
