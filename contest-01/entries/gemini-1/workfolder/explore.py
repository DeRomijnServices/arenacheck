import math
import sim_py

N_SIEGES = 2000
bank = sim_py.lib.create_bank(N_SIEGES, 20261219)

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def dist_xy(x, y):
    return math.hypot(x + 0.5 - 12.0, y + 0.5 - 12.0)

def dist_3d(x, y, z, zscale=1.0):
    return math.sqrt((x + 0.5 - 12.0)**2 + (y + 0.5 - 12.0)**2 + ((z + 0.5 - 1.0) * zscale)**2)

def core_face_dist(x, y, z):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    dz = max(0 - z, 0, z - 1)
    return dx + dy + dz

def order_blocks(cell_map, mode="inner_col"):
    # Every mode MUST output lower z before higher z within any (x, y) column so repairs succeed!
    items = list(cell_map.items())
    if mode == "z_first":
        items.sort(key=lambda kv: (kv[0][2], dist_xy(kv[0][0], kv[0][1])))
    elif mode == "inner_col":
        # Sort columns by distance to core, and within each column sort z ascending!
        # Wait: what if z=3 of inner column comes BEFORE z=0 of second ring?
        # That's STILL completely valid for repair because repair only checks (x, y, z-1) directly below!
        items.sort(key=lambda kv: (dist_xy(kv[0][0], kv[0][1]), kv[0][2]))
    elif mode == "priority_3d":
        # Sort by 3D priority score, breaking ties and enforcing z-order within each column!
        # Since score(x, y, z) increases with z>=1 (and z=0 <= z=1), let's make key strictly increasing in z for fixed (x,y)!
        def key_fn(kv):
            (x, y, z), bt = kv
            # Priority of cell: closer to core in 3D is higher priority; ensure key increases with z for fixed (x,y)
            rxy = dist_xy(x, y)
            # For z=0,1 around core, z=0 must come before z=1!
            return (rxy + 0.45 * max(0, z - 1) + 0.01 * z, z)
        items.sort(key=key_fn)
    return [{"x": x, "y": y, "z": z, "type": bt} for (x, y, z), bt in items]

def make_dome_fort(
    r_dome=3.6,
    z_scale=0.9,
    z_max=5,
    shell_mat="stone",
    inner_mat="stone",
    core_adj_mat=None,
    ram_r_in=None,
    ram_r_out=None,
    ram_mat="wood",
    order_mode="priority_3d",
):
    cells = {}
    # Build dome (always solid down to z=0 or core top so all blocks are repairable)
    dome_set = set()
    for x in range(24):
        for y in range(24):
            for z in range(z_max + 1):
                if is_core(x, y, z):
                    continue
                if dist_3d(x, y, z, z_scale) <= r_dome:
                    dome_set.add((x, y, z))
    # Ensure every block in dome_set has all blocks below it down to ground/core so repair works
    filled = set(dome_set)
    for (x, y, z) in list(dome_set):
        for zz in range(z):
            if not is_core(x, y, zz):
                filled.add((x, y, zz))

    for (x, y, z) in filled:
        # Check if exposed (any 6-neighbor outside filled and not core and z>=0)
        exposed = False
        for dx, dy, dz in ((1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1)):
            nx, ny, nz = x+dx, y+dy, z+dz
            if not is_core(nx, ny, nz) and (nx, ny, nz) not in filled:
                exposed = True
                break
        if exposed:
            bt = shell_mat
        else:
            if inner_mat == "checker":
                bt = "wood" if (x + y + z) % 2 == 1 else "stone"
            else:
                bt = inner_mat
        if core_adj_mat and core_face_dist(x, y, z) == 1:
            bt = core_adj_mat
        cells[(x, y, z)] = bt

    # Add outer z=0 ram ring/annulus
    if ram_r_in is not None and ram_r_out is not None:
        for x in range(24):
            for y in range(24):
                if is_core(x, y, 0) or (x, y, 0) in cells:
                    continue
                r = dist_xy(x, y)
                if ram_r_in <= r <= ram_r_out:
                    if ram_mat == "checker":
                        bt = "wood" if (x + y) % 2 == 0 else "stone"
                    elif ram_mat == "wood_gap":
                        if (x + y) % 2 == 1:
                            continue
                        bt = "wood"
                    elif ram_mat == "wood_fb":
                        # Firebreaks every 4 sectors
                        bt = "stone" if (x in (11, 12) or y in (11, 12)) else "wood"
                    else:
                        bt = ram_mat
                    cells[(x, y, 0)] = bt

    blocks = order_blocks(cells, order_mode)
    return blocks

configs = [
    ("Stone dome r=3.2", dict(r_dome=3.2, z_scale=0.85, z_max=5)),
    ("Stone dome r=3.8", dict(r_dome=3.8, z_scale=0.85, z_max=6)),
    ("Stone dome r=4.3", dict(r_dome=4.3, z_scale=0.85, z_max=6)),
    ("Stone dome r=4.8", dict(r_dome=4.8, z_scale=0.90, z_max=6)),
    ("Stone+Wood inner r=4.0", dict(r_dome=4.0, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="wood")),
    ("Stone+Checker inner r=4.0", dict(r_dome=4.0, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="checker")),
    ("Stone+Wood+IronCore r=4.0", dict(r_dome=4.0, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="wood", core_adj_mat="iron")),
    ("Dome r=3.5 + z0 wood 3.5..8.5", dict(r_dome=3.5, z_scale=0.85, z_max=5, shell_mat="stone", inner_mat="checker", ram_r_in=3.5, ram_r_out=8.5, ram_mat="wood")),
    ("Dome r=3.5 + z0 wood 6.0..10.5", dict(r_dome=3.5, z_scale=0.85, z_max=5, shell_mat="stone", inner_mat="checker", ram_r_in=6.0, ram_r_out=10.5, ram_mat="wood")),
    ("Dome r=3.5 + z0 wood_gap 5.0..11.0", dict(r_dome=3.5, z_scale=0.85, z_max=5, shell_mat="stone", inner_mat="checker", ram_r_in=5.0, ram_r_out=11.0, ram_mat="wood_gap")),
    ("Dome r=3.8 + z0 wood_fb 5.5..9.5", dict(r_dome=3.8, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="checker", ram_r_in=5.5, ram_r_out=9.5, ram_mat="wood_fb")),
    ("Dome r=3.8 + z0 stone 1.0..5.5", dict(r_dome=3.8, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="checker", ram_r_in=1.0, ram_r_out=5.5, ram_mat="stone")),
    ("All checker dome r=4.5 + z0 wood_gap", dict(r_dome=4.5, z_scale=0.85, z_max=6, shell_mat="stone", inner_mat="checker", ram_r_in=4.5, ram_r_out=10.5, ram_mat="wood_gap")),
    ("Pure wood checker (isolated!) r=4.8", dict(r_dome=4.8, z_scale=0.85, z_max=6, shell_mat="wood", inner_mat="wood")),
]

print(f"{'Name':38s} | {'Blk':>3s} | {'Cost':>4s} | {'Waves':>11s} | {'CoinsL':>6s} | {'RamD':>4s} | {'BldD':>4s} | {'No$':>4s}")
print("-" * 98)
for name, kw in configs:
    blocks = make_dome_fort(**kw)
    cost = sim_py.fort_cost(blocks)
    if cost > 1000 or sim_py.validate(blocks) != 0:
        print(f"{name:38s} | {len(blocks):3d} | {cost:4d} | INVALID (err={sim_py.validate(blocks)})")
        continue
    d = sim_py.evaluate_diag(bank, blocks)
    print(f"{name:38s} | {len(blocks):3d} | {cost:4d} | {d.mean_waves:5.2f}+-{d.se_waves:4.2f} | {d.mean_coins_left:6.1f} | {d.ram_deaths:4d} | {d.boulder_deaths:4d} | {d.out_of_coins:4d}")
