import math, random, time
import sim_py

# Fast 400-siege screening bank + 2000-siege validation bank
bank400 = sim_py.lib.create_bank(400, 999111)
bank2000 = sim_py.lib.create_bank(2000, 20261219)

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def dist_xy(x, y):
    return math.hypot(x + 0.5 - 12.0, y + 0.5 - 12.0)

def core_face_dist(x, y, z):
    return max(11 - x, 0, x - 12) + max(11 - y, 0, y - 12) + max(0 - z, 0, z - 1)

def build_profile_fort(
    rz,             # list of radii for z=0, 1, 2, ...
    mat_mode="stone_crust_checker",
    ram_rings=None, # e.g. (r_in, r_out, mat)
    order_mode="inner_col",
):
    # Ensure rz is non-increasing for z>=2 (and z=1 <= z=0) so every block has support directly below it!
    # Wait: at z=2, x in {11,12}, y in {11,12} sits on core (r <= 0.75)!
    filled = set()
    for z, rmax in enumerate(rz):
        if rmax <= 0:
            continue
        for x in range(24):
            for y in range(24):
                if is_core(x, y, z):
                    continue
                if dist_xy(x, y) <= rmax:
                    # Check repairable support directly below
                    if z == 0 or is_core(x, y, z - 1) or (x, y, z - 1) in filled:
                        filled.add((x, y, z))

    cells = {}
    for (x, y, z) in filled:
        exposed = False
        for dx, dy, dz in ((1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1)):
            nx, ny, nz = x+dx, y+dy, z+dz
            if not is_core(nx, ny, nz) and (nx, ny, nz) not in filled:
                exposed = True
                break
        cfd = core_face_dist(x, y, z)

        if mat_mode == "all_stone":
            bt = "stone"
        elif mat_mode == "stone_crust_wood":
            bt = "stone" if exposed else "wood"
        elif mat_mode == "stone_crust_checker":
            bt = "stone" if exposed else ("wood" if (x + y + z) % 2 == 1 else "stone")
        elif mat_mode == "stone_crust_wood_fb":
            # Stone crust, interior wood EXCEPT x==11 and y==11 stone firebreak cross!
            if exposed:
                bt = "stone"
            elif x == 11 or y == 11:
                bt = "stone"
            else:
                bt = "wood"
        elif mat_mode == "iron_core_stone_crust_wood_fb":
            if cfd == 1:
                bt = "iron"
            elif exposed or x == 11 or y == 11:
                bt = "stone"
            else:
                bt = "wood"
        elif mat_mode == "iron_z01_stone_crust_wood_fb":
            if cfd == 1 and z <= 1:
                bt = "iron"
            elif exposed or x == 11 or y == 11:
                bt = "stone"
            else:
                bt = "wood"
        elif mat_mode == "wood_isolated":
            # 3D checkerboard everywhere: wood NEVER touches wood!
            bt = "wood" if (x + y + z) % 2 == 1 else "stone"
        elif mat_mode == "all_wood_fb":
            # Even exterior uses wood in clusters <= 4 separated by stone!
            if (x % 2 == 0 and y % 2 == 0) or z == len(rz) - 1:
                bt = "stone"
            else:
                bt = "wood"
        else:
            bt = "stone"
        cells[(x, y, z)] = bt

    if ram_rings is not None:
        r_in, r_out, rmat = ram_rings
        for x in range(24):
            for y in range(24):
                if is_core(x, y, 0) or (x, y, 0) in cells:
                    continue
                r = dist_xy(x, y)
                if r_in <= r <= r_out:
                    if rmat == "wood":
                        bt = "wood"
                    elif rmat == "wood_fb":
                        # 8 radial stone firebreaks so any wood arc is <= 5 blocks!
                        ang = int((math.atan2(y + 0.5 - 12.0, x + 0.5 - 12.0) + math.pi) / (math.pi / 4) * 4)
                        if x in (11, 12) and (y % 2 == 0):
                            bt = "stone"
                        elif y in (11, 12) and (x % 2 == 0):
                            bt = "stone"
                        elif abs(x - y) <= 0 or abs(x + y - 23) <= 0:
                            bt = "stone"
                        else:
                            bt = "wood"
                    elif rmat == "wood_iso":
                        bt = "wood" if (x + y) % 2 == 0 else "stone"
                    elif rmat == "stone":
                        bt = "stone"
                    elif rmat == "rings_wood":
                        # Disconnected concentric rings: radial gap of 1 cell!
                        ir = int(round(r))
                        if ir % 2 == 1:
                            continue
                        # Break ring every 6 cells with 1 gap!
                        if (x == 11 or y == 11):
                            bt = "stone"
                        else:
                            bt = "wood"
                    cells[(x, y, 0)] = bt

    items = list(cells.items())
    if order_mode == "inner_col":
        items.sort(key=lambda kv: (dist_xy(kv[0][0], kv[0][1]), kv[0][2]))
    elif order_mode == "z0_inner_first":
        # Repair core-adjacent z=0,1,2 first, then inner dome, then outer ram rings!
        def kfn(kv):
            (x, y, z), _ = kv
            r = dist_xy(x, y)
            return (r + 0.35 * max(0, z - 1), z)
        items.sort(key=kfn)
    return [{"x": x, "y": y, "z": z, "type": bt} for (x, y, z), bt in items]

results = []

# Sweep dome profiles and ram shields
profiles = [
    [2.6, 2.6, 2.3, 1.9],
    [2.9, 2.9, 2.6, 2.3, 1.6],
    [3.2, 3.2, 2.9, 2.6, 1.9],
    [3.5, 3.5, 3.2, 2.6, 2.2],
    [3.7, 3.5, 3.2, 2.9, 2.3, 1.6],
    [4.2, 3.6, 3.2, 2.6, 2.2],
    [4.6, 3.5, 3.2, 2.6, 1.9],
    [5.2, 3.2, 2.9, 2.3, 1.6],
    [5.8, 3.2, 2.9, 2.3, 1.6],
    [6.4, 3.5, 3.2, 2.6, 1.9],
]

mat_modes = [
    "all_stone",
    "stone_crust_wood",
    "stone_crust_checker",
    "stone_crust_wood_fb",
    "iron_core_stone_crust_wood_fb",
    "iron_z01_stone_crust_wood_fb",
    "wood_isolated",
]

ram_opts = [
    None,
    (5.5, 8.5, "wood"),
    (6.0, 9.5, "wood"),
    (6.0, 9.5, "wood_fb"),
    (6.5, 10.2, "wood"),
    (4.5, 8.5, "rings_wood"),
    (3.2, 6.2, "stone"),
    (3.2, 7.2, "wood_iso"),
]

t0 = time.time()
tested = 0
for rz in profiles:
    for mm in mat_modes:
        for ro in ram_opts:
            blocks = build_profile_fort(rz, mm, ro, "z0_inner_first")
            cost = sim_py.fort_cost(blocks)
            if cost > 1000:
                continue
            tested += 1
            d = sim_py.evaluate_diag(bank400, blocks, False, 400)
            results.append((d.mean_waves, cost, len(blocks), rz, mm, ro, d.ram_deaths, d.boulder_deaths, d.out_of_coins))

results.sort(reverse=True, key=lambda x: x[0])
print(f"Tested {tested} valid forts on 400 sieges in {time.time()-t0:.2f}s. Top 20:")
for r in results[:20]:
    mw, cost, nb, rz, mm, ro, rd, bd, ooc = r
    print(f"Waves={mw:5.2f} | Cost={cost:4d} | Blk={nb:3d} | RamD={rd:3d} BldD={bd:3d} No$={ooc:3d} | rz={rz} | {mm} | ram={ro}")

print("\nRe-evaluating top 8 on 2000 sieges:")
for r in results[:8]:
    _, cost, nb, rz, mm, ro, _, _, _ = r
    blocks = build_profile_fort(rz, mm, ro, "z0_inner_first")
    d = sim_py.evaluate_diag(bank2000, blocks, False, 2000)
    print(f"2000-siege: {d.mean_waves:5.3f} +- {d.se_waves:4.3f} | Cost={cost:4d} | CoinsL={d.mean_coins_left:5.1f} | RamD={d.ram_deaths:4d} BldD={d.boulder_deaths:4d} No$={d.out_of_coins:4d} | rz={rz} | {mm} | ram={ro}")
