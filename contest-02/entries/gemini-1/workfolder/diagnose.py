import ctypes
import math
import sim_lib

sim_lib._lib.diagnose_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
]
sim_lib._lib.diagnose_fort.restype = None


def diag(blocks, ns=200):
    n, xs, ys, zs, ts = sim_lib.to_arrays(blocks)
    sim_lib._lib.diagnose_fort(n, xs, ys, zs, ts, ns)


def core_dist(x, y):
    dx = max(0, 11 - x, x - 12)
    dy = max(0, 11 - y, y - 12)
    return math.hypot(dx, dy), max(dx, dy)


def build_fort(r_max=2.9, z_top=5, base_z1_mat=2, pillar_mat=2, shell_mat=2, core_mat=2, ram_r=9.5, ram_mode="wood", cone_slope=0.8):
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

    for z in (0, 1):
        for x in range(8, 16):
            for y in range(8, 16):
                _, cheb = core_dist(x, y)
                if cheb == 3 and (9 <= x <= 14 or 9 <= y <= 14):
                    add(x, y, z, pillar_mat)

    for x in range(9, 15):
        for y in range(9, 15):
            edist, _ = core_dist(x, y)
            if edist <= r_max:
                add(x, y, 1, base_z1_mat)

    dome_cells = []
    for z in range(0, z_top + 1):
        for x in range(0, 24):
            for y in range(0, 24):
                edist, cheb = core_dist(x, y)
                if edist <= r_max:
                    max_z_here = z_top - int(cone_slope * edist)
                    if z <= max_z_here:
                        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                            continue
                        if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                            continue
                        t = core_mat if cheb == 0 else shell_mat
                        dome_cells.append((z, edist, x, y, t))
    dome_cells.sort(key=lambda item: (item[1], item[2], item[3], item[0]))
    for z, edist, x, y, t in dome_cells:
        add(x, y, z, t)

    ram_cells = []
    for x in range(0, 24):
        for y in range(0, 24):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            edist, cheb = core_dist(x, y)
            if edist <= ram_r:
                if ram_mode == "wood":
                    t = 1
                elif ram_mode == "cb_ws":
                    t = 1 if (x + y) % 2 == 0 else 2
                elif ram_mode == "cb_w":
                    t = 1 if (x + y) % 2 == 0 else 0
                elif ram_mode == "stone":
                    t = 2
                elif ram_mode == "stone_in_cb_out":
                    t = 2 if edist <= 5.2 else (1 if (x + y) % 2 == 0 else 0)
                if t:
                    ram_cells.append((edist, x, y, t))
    ram_cells.sort()
    for edist, x, y, t in ram_cells:
        add(x, y, 0, t)

    return blocks


sim_lib.init_sieges(200, 42)
for mode in ["wood", "cb_w", "cb_ws", "stone_in_cb_out"]:
    for bm in [2, 3]:
        for rmax in [2.3, 2.9, 3.3]:
            b = build_fort(r_max=rmax, z_top=6, base_z1_mat=bm, pillar_mat=2, shell_mat=2, core_mat=2, ram_r=10.5, ram_mode=mode, cone_slope=0.8)
            c = sim_lib.total_cost(b)
            if c <= 1000 and sim_lib.validate(b) == 0:
                print(f"mode={mode:15s} bm={bm} r={rmax}: ", end="")
                diag(b, 200)
