import math
import sim_py

bank2000 = sim_py.lib.create_bank(2000, 20261219)

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def dxyz(x, y, z):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    dz = max(0 - z, 0, z - 1)
    return dx, dy, dz

def build_l1_fort(
    k3d=3.0,
    p_norm=1.0,
    z_weight=1.0,
    k_ram=6.0,
    p_ram=1.0,
    ram_r_min=0.0,
    dome_mat="stone",
    core1_mat="stone",
    ram_mat="stone",
    prio_z_w=0.35,
):
    cells = {}
    # 3D dome around core
    for x in range(24):
        for y in range(24):
            for z in range(10):
                if is_core(x, y, z):
                    continue
                dx, dy, dz = dxyz(x, y, z)
                dist = (dx**p_norm + dy**p_norm + (dz * z_weight)**p_norm) ** (1.0 / p_norm)
                if dist <= k3d + 1e-9:
                    l1 = dx + dy + dz
                    if l1 == 1:
                        bt = core1_mat
                    elif dome_mat == "checker":
                        bt = "wood" if (x + y + z) % 2 == 1 else "stone"
                    elif dome_mat == "crust_wood":
                        # Check if outer layer
                        dist_up = (dx**p_norm + dy**p_norm + ((dz + 1) * z_weight)**p_norm) ** (1.0 / p_norm)
                        bt = "stone" if dist > k3d - 0.95 or dist_up > k3d + 1e-9 else "wood"
                    elif dome_mat == "crust_checker":
                        bt = "stone" if dist > k3d - 0.95 else ("wood" if (x + y + z) % 2 == 1 else "stone")
                    else:
                        bt = dome_mat
                    cells[(x, y, z)] = bt

    # 2D z=0 ram diamond
    for x in range(24):
        for y in range(24):
            if is_core(x, y, 0) or (x, y, 0) in cells:
                continue
            dx, dy, _ = dxyz(x, y, 0)
            r = (dx**p_ram + dy**p_ram) ** (1.0 / p_ram)
            if ram_r_min <= r <= k_ram + 1e-9:
                if ram_mat == "checker":
                    bt = "wood" if (x + y) % 2 == 0 else "stone"
                elif ram_mat == "wood_fb":
                    bt = "stone" if (dx == 0 or dy == 0) else "wood"
                elif ram_mat == "inner_stone_outer_wood":
                    bt = "stone" if r <= 4.0 else ("stone" if (dx == 0 or dy == 0) else "wood")
                else:
                    bt = ram_mat
                cells[(x, y, 0)] = bt

    # Ensure strict bottom-up repairability
    valid_cells = {}
    for z in range(10):
        for (x, y, zz), bt in cells.items():
            if zz == z:
                if z == 0 or is_core(x, y, z - 1) or (x, y, z - 1) in valid_cells:
                    valid_cells[(x, y, z)] = bt

    items = list(valid_cells.items())
    def kfn(kv):
        (x, y, z), _ = kv
        dx, dy, dz = dxyz(x, y, z)
        # Strict increasing in z for fixed (x, y)!
        return (dx + dy + prio_z_w * dz + 0.001 * z, z)
    items.sort(key=kfn)
    return [{"x": x, "y": y, "z": z, "type": bt} for (x, y, z), bt in items]

results = []
for p_norm in [1.0, 1.2, 1.4]:
    for k3d in [2.0, 2.5, 3.0, 3.4, 3.8, 4.2]:
        for zw in [0.85, 1.0, 1.2]:
            for k_ram in [4.0, 5.0, 6.0, 7.0, 8.0]:
                for (c1m, dm, rm) in [
                    ("stone", "stone", "stone"),
                    ("iron",  "stone", "stone"),
                    ("stone", "stone", "checker"),
                    ("stone", "stone", "inner_stone_outer_wood"),
                    ("iron",  "crust_checker", "stone"),
                    ("stone", "crust_checker", "stone"),
                ]:
                    blocks = build_l1_fort(k3d=k3d, p_norm=p_norm, z_weight=zw, k_ram=k_ram, p_ram=1.0,
                                           dome_mat=dm, core1_mat=c1m, ram_mat=rm)
                    cost = sim_py.fort_cost(blocks)
                    if cost > 1000 or cost < 150:
                        continue
                    # Quick 300-siege filter using slice? evaluate_diag uses full bank2000, wait let's create a 300 bank!
                    results.append((blocks, cost, (p_norm, k3d, zw, k_ram, c1m, dm, rm)))

bank250 = sim_py.lib.create_bank(250, 555666)
print(f"Screening {len(results)} L1/Lp octahedral-diamond forts on 250 sieges...")
scored = []
for blocks, cost, params in results:
    d = sim_py.evaluate_diag(bank250, blocks, False, 250)
    scored.append((d.mean_waves, cost, len(blocks), params, blocks))

scored.sort(reverse=True, key=lambda x: x[0])
print("\nTop 15 on 250-siege screen, re-evaluated on 2000 sieges:")
best2000 = []
for mw250, cost, nb, params, blocks in scored[:18]:
    d = sim_py.evaluate_diag(bank2000, blocks, False, 2000)
    best2000.append((d.mean_waves, d, cost, nb, params, blocks))

best2000.sort(reverse=True, key=lambda x: x[0])
for mw, d, cost, nb, params, blocks in best2000[:12]:
    print(f"2000-siege: {d.mean_waves:6.3f} +- {d.se_waves:4.3f} | Cost={cost:4d} Blk={nb:3d} | CoinsL={d.mean_coins_left:5.1f} | RamD={d.ram_deaths:4d} BldD={d.boulder_deaths:4d} No$={d.out_of_coins:4d} | {params}")

if best2000:
    sim_py.save_fort(best2000[0][5], "best_l1.json")
