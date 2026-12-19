import time
from sim import Simulator, save_fort

sim = Simulator(n_sieges=400, seed=20261219)

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def sort_blocks_for_repair(block_dict, priority_fn):
    """
    Given {(x,y,z): type_int}, order blocks so that:
    1) Within every (x, y) column, lower z ALWAYS precedes higher z?
       WAIT: What if inner z=2 is more urgent than outer z=0?
       In different (x, y) columns, (x1, y1) and (x2, y2) NEVER depend on each other for repair!
       Repair rule: 'if the cell directly below it is ground, core or a standing block at that moment.'
       ONLY (x, y, z-1) affects repair of (x, y, z)!! Different (x, y) columns are 100% independent during repair!
       AND within a single (x, y) column, if priority(x, y, z) is non-decreasing with z (or we sort by (column_priority(x,y), z) or topological priority), lower z always comes before higher z!
    """
    # Note: even across z in the same column, we can prioritize z=0,1,2 of inner ring BEFORE z=3,4 of inner ring!
    # As long as for every (x, y, z), key(x, y, z-1) < key(x, y, z), bottom-up repair in 1 pass is 100% guaranteed!
    items = []
    # Enforce monotonic key up each column: effective_key(x,y,z) = max_{z' <= z} raw_key(x,y,z') + z * 1e-6
    by_col = {}
    for (x, y, z), t in block_dict.items():
        by_col.setdefault((x, y), []).append((z, t))
    for (x, y), zlist in by_col.items():
        zlist.sort()
        cur_max = None
        for z, t in zlist:
            rk = priority_fn(x, y, z, t)
            if cur_max is None or rk > cur_max:
                cur_max = rk
            items.append((cur_max, z, x, y, t))
    items.sort()
    return [(x, y, z, t) for (_, z, x, y, t) in items]

def default_prio(x, y, z, t):
    dmax = max(abs(x - 11.5), abs(y - 11.5))
    dmin = min(abs(x - 11.5), abs(y - 11.5))
    return (dmax, dmin, z)

# Test 1: Tight stone bunker + outer z=0 ram rings!
def make_design(
    bunker_r2_z=4,      # height of 8 face-adjacent r=2 cols
    bunker_diag_z=3,    # height of 4 corner r=2 cols
    core_roof_z=4,      # max z+1 on top of core (z in 2..core_roof_z-1)
    r3_z_start=0,       # r=3 start z (0 if grounded, >0 if overhang!)
    r3_z_end=0,         # r=3 end z
    bunker_mat=2,       # 2=stone, 3=iron, 21=checkerboard stone/wood
    core_mat=2,         # material for innermost 20 cells
    ram_rings=(),       # tuple of (r, mat_mode) at z=0
):
    bd = {}
    # Core roof (11..12, 11..12, z=2..core_roof_z-1)
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, core_roof_z):
                mat = core_mat if z == 2 else bunker_mat
                if mat == 21:
                    mat = 1 if (x + y + z) % 2 == 0 else 2
                bd[(x, y, z)] = mat

    # r=2 ring (max(|x-11.5|, |y-11.5|) == 1.5)
    for x in range(10, 14):
        for y in range(10, 14):
            if x in (11, 12) and y in (11, 12):
                continue
            is_corner = (x in (10, 13)) and (y in (10, 13))
            zmax = bunker_diag_z if is_corner else bunker_r2_z
            for z in range(0, zmax):
                if not is_corner and z <= 2:
                    mat = core_mat
                else:
                    mat = bunker_mat
                if mat == 21:
                    mat = 1 if (x + y + z) % 2 == 0 else 2
                bd[(x, y, z)] = mat

    # Optional r=3 shell
    if r3_z_end > r3_z_start:
        for x in range(9, 15):
            for y in range(9, 15):
                if 10 <= x <= 13 and 10 <= y <= 13:
                    continue
                for z in range(r3_z_start, r3_z_end):
                    mat = bunker_mat
                    if mat == 21:
                        mat = 1 if (x + y + z) % 2 == 0 else 2
                    bd[(x, y, z)] = mat

    # Outer z=0 ram rings
    for r, mode in ram_rings:
        # r in 2..12 means max(|x-11.5|, |y-11.5|) == r - 0.5
        lo = 12 - r
        hi = 11 + r
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x != lo and x != hi and y != lo and y != hi:
                    continue
                if (x, y, 0) in bd:
                    continue
                if mode == "wood":
                    bd[(x, y, 0)] = 1
                elif mode == "stone":
                    bd[(x, y, 0)] = 2
                elif mode == "firebreak":
                    # Wood with a stone block every 5 cells so max fire loss <= 4!
                    bd[(x, y, 0)] = 2 if ((x + 2 * y) % 5 == 0) else 1
                elif mode == "checker_ws":
                    bd[(x, y, 0)] = 1 if ((x + y) % 2 == 0) else 2

    blocks = sort_blocks_for_repair(bd, default_prio)
    return blocks

configs = [
    ("tight_stone_no_ram", dict(bunker_r2_z=4, bunker_diag_z=3, core_roof_z=4, bunker_mat=2, core_mat=2, ram_rings=[])),
    ("tight_stone_ram7_11_wood", dict(bunker_r2_z=4, bunker_diag_z=3, core_roof_z=4, bunker_mat=2, core_mat=2, ram_rings=[(r, "wood") for r in range(7, 12)])),
    ("tight_stone_ram6_11_fb", dict(bunker_r2_z=4, bunker_diag_z=3, core_roof_z=4, bunker_mat=2, core_mat=2, ram_rings=[(r, "firebreak") for r in range(6, 12)])),
    ("tight_stone_ram7_11_fb", dict(bunker_r2_z=4, bunker_diag_z=4, core_roof_z=5, bunker_mat=2, core_mat=2, ram_rings=[(r, "firebreak") for r in range(7, 12)])),
    ("iron_core_ram7_11_fb", dict(bunker_r2_z=4, bunker_diag_z=3, core_roof_z=5, bunker_mat=2, core_mat=3, ram_rings=[(r, "firebreak") for r in range(7, 12)])),
    ("checker_bunker_ram7_11_fb", dict(bunker_r2_z=5, bunker_diag_z=4, core_roof_z=5, bunker_mat=21, core_mat=2, ram_rings=[(r, "firebreak") for r in range(7, 12)])),
    ("r3_stone_ram7_11_fb", dict(bunker_r2_z=4, bunker_diag_z=4, core_roof_z=5, r3_z_start=0, r3_z_end=4, bunker_mat=2, core_mat=2, ram_rings=[(r, "firebreak") for r in range(7, 12)])),
    ("r3_overhang_z2_4_ram7_11_fb", dict(bunker_r2_z=5, bunker_diag_z=4, core_roof_z=5, r3_z_start=2, r3_z_end=5, bunker_mat=2, core_mat=2, ram_rings=[(r, "firebreak") for r in range(7, 12)])),
]

for name, kw in configs:
    b = make_design(**kw)
    err, cost = sim.validate(b)
    if err != 0:
        print(f"{name:30s} INVALID err={err} cost={cost}")
    else:
        avg = sim.evaluate(b)
        print(f"{name:30s} cost={cost:4d} n={len(b):3d} -> avg={avg:.3f} waves")
