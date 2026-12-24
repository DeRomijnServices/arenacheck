import ctypes
import math
import sim_lib

sim_lib._lib.diagnose_fort.argtypes = [
    ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.c_int,
]
sim_lib._lib.diagnose_fort.restype = None


def diag(blocks, ns=250):
    n, xs, ys, zs, ts = sim_lib.to_arrays(blocks)
    sim_lib._lib.diagnose_fort(n, xs, ys, zs, ts, ns)


def core_dist(x, y):
    dx = max(0, 11 - x, x - 12)
    dy = max(0, 11 - y, y - 12)
    return math.hypot(dx, dy), max(dx, dy), min(dx, dy)


def build_v7(
    dome_r=2.1,
    z_top=5,
    cone_slope=0.6,
    base_mat=3,         # z=1 overhang: 3=iron, 2=stone
    pillar_mat=2,       # d=3 bridge pillars z=0,1
    dome_mat=2,         # 2=stone, 5=wood_inside_stone_skin
    cardinal_stone_d=6, # stone in cardinal lanes (min(dx,dy) <= 1) up to cheb <= cardinal_stone_d
    diag_stone_d=3,     # stone in off-cardinal up to cheb <= diag_stone_d
    wood_max_cheb=10,   # wood ram stopper up to cheb <= 10 (x,y in 1..22)
    firebreak=True,     # break wood carpet into disconnected chunks with stone/gaps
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

    # 1. Always build full support bridges for ALL z=1 overhang cells used!
    # For any (x,y,1) in 9..14 x 9..14 with ed <= dome_r:
    # - if x in 9..10: bridge (8, y, 0..1) and (9, y, 1)
    # - if x in 13..14: bridge (15, y, 0..1) and (14, y, 1)
    # - if y in 9..10: bridge (x, 8, 0..1) and (x, 9, 1)
    # - if y in 13..14: bridge (x, 15, 0..1) and (x, 14, 1)
    overhang = []
    bridges_d3 = set()
    bridges_d2 = set()
    for x in range(9, 15):
        for y in range(9, 15):
            if 11 <= x <= 12 and 11 <= y <= 12:
                continue
            ed, ch, mn = core_dist(x, y)
            if ed <= dome_r:
                overhang.append((ed, x, y))
                # Connect via shortest path to d=3!
                if x <= 10:
                    bridges_d3.add((8, y))
                    bridges_d2.add((9, y))
                elif x >= 13:
                    bridges_d3.add((15, y))
                    bridges_d2.add((14, y))
                if y <= 10:
                    bridges_d3.add((x, 8))
                    bridges_d2.add((x, 9))
                elif y >= 13:
                    bridges_d3.add((x, 15))
                    bridges_d2.add((x, 14))

    for bx, by in sorted(bridges_d3):
        add(bx, by, 0, pillar_mat)
        add(bx, by, 1, pillar_mat)
    for bx, by in sorted(bridges_d2):
        add(bx, by, 1, base_mat)
    overhang.sort()
    for ed, x, y in overhang:
        add(x, y, 1, base_mat)

    # 2. Dome columns sorted inner-to-outer, bottom-up z!
    dome_cells = []
    for x in range(0, 24):
        for y in range(0, 24):
            ed, ch, mn = core_dist(x, y)
            if ed <= dome_r:
                max_z = int(round(z_top - cone_slope * ed))
                for z in range(0, max_z + 1):
                    if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                        continue
                    if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                        continue
                    if z == 1 and 9 <= x <= 14 and 9 <= y <= 14:
                        continue
                    if dome_mat == 5:
                        is_skin = (z == max_z) or (ed > dome_r - 0.9)
                        t = 2 if is_skin else 1
                    else:
                        t = dome_mat
                    dome_cells.append((ed, x, y, z, t))

    dome_cells.sort(key=lambda it: (it[0], it[1], it[2], it[3]))
    for ed, x, y, z, t in dome_cells:
        add(x, y, z, t)

    # 3. Angular-optimized z=0 Ram Field!
    ram_cells = []
    for x in range(0, 24):
        for y in range(0, 24):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            ed, ch, mn = core_dist(x, y)
            if ch > wood_max_cheb:
                continue
            # Also skip huge diagonal corners where (1 + |tan theta|) already has 16+ cells!
            if ed > wood_max_cheb + 1.2:
                continue
            t = 0
            if mn <= 1 and ch <= cardinal_stone_d:
                t = 2
            elif mn == 2 and ch <= max(diag_stone_d, cardinal_stone_d - 1):
                t = 2
            elif ch <= diag_stone_d:
                t = 2
            else:
                if firebreak and (x == 11 or y == 11) and ch <= 8:
                    # Wait: cardinal lanes already have stone up to cardinal_stone_d!
                    t = 1
                else:
                    t = 1
            if t:
                ram_cells.append((ed, x, y, t))

    ram_cells.sort()
    for ed, x, y, t in ram_cells:
        add(x, y, 0, t)

    return blocks


if __name__ == "__main__":
    sim_lib.init_sieges(250, 42)
    best = (0, None, "")
    for dr in [1.5, 2.1, 2.3, 2.9, 3.2]:
        for zt in [4, 5, 6]:
            for cs in [0.4, 0.7]:
                for bm in [2, 3]:
                    for dm in [2, 5]:
                        for csd in [4, 6, 7]:
                            for dsd in [3, 4]:
                                for wmc in [9, 10]:
                                    b = build_v7(dr, zt, cs, bm, 2, dm, csd, dsd, wmc, False)
                                    c = sim_lib.total_cost(b)
                                    if c <= 1000 and sim_lib.validate(b) == 0:
                                        avg = sim_lib.evaluate(b, 250)
                                        if avg > best[0]:
                                            desc = f"dr={dr} zt={zt} cs={cs} bm={bm} dm={dm} csd={csd} dsd={dsd} wmc={wmc} cost={c}(rep={1000-c})"
                                            best = (avg, b, desc)
                                            print(f"BEST {avg:.2f} | {desc}")
    print("\nTop design diagnostic:")
    if best[1]:
        diag(best[1], 250)
        sim_lib.save_fort(best[1], "fort.json")
        print("Saved new best fort.json!")
