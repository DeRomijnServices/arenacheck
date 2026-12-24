import ctypes
import math
import sim_lib

sim_lib._lib.diagnose_fort.argtypes = [
    ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.c_int,
]
sim_lib._lib.diagnose_fort.restype = None

def diag(blocks, ns=200):
    n, xs, ys, zs, ts = sim_lib.to_arrays(blocks)
    sim_lib._lib.diagnose_fort(n, xs, ys, zs, ts, ns)

def core_dist(x, y):
    dx = max(0, 11 - x, x - 12)
    dy = max(0, 11 - y, y - 12)
    return math.hypot(dx, dy), max(dx, dy)


def build_v6(
    dome_r=2.3,
    z_top=5,
    cone_slope=0.8,
    base_mat=3,       # z=1 overhang material (2=stone, 3=iron)
    pillar_mat=2,     # d=3 support pillar material at z=0,1
    dome_mat=1,       # repairable dome material: 1=wood, 2=stone, 4=cb_ws, 5=wood_with_stone_skin
    ram_inner_r=4.3,  # stone ram inner radius
    ram_inner_mat=2,
    ram_outer_r=9.5,  # wood/cb ram outer radius (exclude x,y in 0,23!)
    ram_outer_mat=1,  # 1=wood, 4=cb_ws, 6=rings_every_2
):
    blocks = []
    seen = set()

    def add(x, y, z, t):
        if (x, y, z) in seen or t == 0:
            return
        if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
            return
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return
        if not (0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10):
            return
        seen.add((x, y, z))
        blocks.append((x, y, z, t))

    # 1. Support pillars at d=3 (only where needed to support z=1 overhang!)
    # Wait: which d=3 pillars are actually needed to support (x,y,1) with edist <= dome_r?
    overhang_z1 = []
    for x in range(9, 15):
        for y in range(9, 15):
            if 11 <= x <= 12 and 11 <= y <= 12:
                continue
            ed, ch = core_dist(x, y)
            if ed <= dome_r:
                overhang_z1.append((ed, x, y))

    # Determine minimal or full d=3 pillars: (8, 10..13), (15, 10..13), (10..13, 8), (10..13, 15)
    # Wait: does (8, 10..13) + (15, 10..13) + (10..13, 8) + (10..13, 15) = 16 pillars support ALL of 9..14 x 9..14 except (9,9),(9,14),(14,9),(14,14)?
    # Even (9,9,1) is 1 step from (8,9) or 1 step from (9,10) -> wait: (9,10,1) is 1 step from (8,10,1), so (9,9,1) is 2 steps from (8,10,1)!
    # So 16 pillars support EVERY cell in 9..14 x 9..14! If dome_r < 2.2, even 8 pillars ((8,11..12), etc.) suffice if <=2 steps:
    # Check: from (8,11,1) [0 steps] -> (9,11,1) [1 step] -> (10,11,1) [2 steps]! What about (10,10,1)? Needs (8,10,1) or (10,8,1)!
    p_lo = 10 if dome_r >= 1.4 else 11
    p_hi = 13 if dome_r >= 1.4 else 12
    for z in (0, 1):
        for v in range(p_lo, p_hi + 1):
            add(8, v, z, pillar_mat)
            add(15, v, z, pillar_mat)
            add(v, 8, z, pillar_mat)
            add(v, 15, z, pillar_mat)

    # 2. Overhanging z=1 base
    overhang_z1.sort()
    for ed, x, y in overhang_z1:
        add(x, y, 1, base_mat)

    # 3. Dome z >= 0 (sorted inner-to-outer, bottom-up z!)
    dome_cells = []
    for x in range(0, 24):
        for y in range(0, 24):
            ed, ch = core_dist(x, y)
            if ed <= dome_r:
                max_z = int(round(z_top - cone_slope * ed))
                for z in range(0, max_z + 1):
                    if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                        continue
                    if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                        continue
                    if z == 1 and 9 <= x <= 14 and 9 <= y <= 14:
                        continue  # already added as base_mat
                    if dome_mat == 4:
                        t = 1 if (x + y + z) % 2 == 0 else 2
                    elif dome_mat == 5:
                        is_skin = (z == max_z) or (ed > dome_r - 1.0)
                        t = 2 if is_skin else 1
                    else:
                        t = dome_mat
                    dome_cells.append((ed, x, y, z, t))

    dome_cells.sort(key=lambda it: (it[0], it[1], it[2], it[3]))
    for ed, x, y, z, t in dome_cells:
        add(x, y, z, t)

    # 4. Ram field at z=0 (strictly inside 1..22 so edge z0=0.5 boulders climb over z=1!)
    ram_cells = []
    for x in range(1, 23):
        for y in range(1, 23):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            ed, ch = core_dist(x, y)
            t = 0
            if ed <= ram_inner_r:
                t = ram_inner_mat
            elif ed <= ram_outer_r:
                if ram_outer_mat == 4:
                    t = 1 if (x + y) % 2 == 0 else 2
                elif ram_outer_mat == 6:
                    t = 1 if (x + y) % 2 == 0 else 0
                else:
                    t = ram_outer_mat
            if t:
                ram_cells.append((ed, x, y, t))
    ram_cells.sort()
    for ed, x, y, t in ram_cells:
        add(x, y, 0, t)

    return blocks


sim_lib.init_sieges(200, 42)
best = (0, None, "")
for dr in [1.5, 2.1, 2.5, 3.1]:
    for zt in [4, 5, 6, 7]:
        for bm in [2, 3]:
            for dm in [1, 2, 4, 5]:
                for rir, rim in [(3.6, 2), (4.5, 2), (3.6, 1)]:
                    for ror, rom in [(8.5, 1), (9.8, 1), (9.8, 4), (9.8, 6)]:
                        b = build_v6(dr, zt, 0.7, bm, bm, dm, rir, rim, ror, rom)
                        c = sim_lib.total_cost(b)
                        if c <= 1000 and sim_lib.validate(b) == 0:
                            avg = sim_lib.evaluate(b, 200)
                            if avg > best[0]:
                                desc = f"dr={dr} zt={zt} bm={bm} dm={dm} ri=({rir},{rim}) ro=({ror},{rom}) cost={c}(rep={1000-c})"
                                best = (avg, b, desc)
                                print(f"BEST {avg:.2f} | {desc}")

print("\nDiagnosing top design:")
if best[1]:
    diag(best[1], 200)
