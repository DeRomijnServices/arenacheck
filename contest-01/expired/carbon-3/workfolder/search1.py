from explore import lib, eval_blocks, COST, TYPE_MAP

NS = 1000
sieges = lib.generate_sieges(NS, 424242)

def make_fort(citadel_d, citadel_z, roof_z, cit_mat,
              ram_rings=(), ram_mat="wood", ram_checker=False,
              inner_iron_z0=False, inner_iron_roof=False,
              overhang_d2_z=None):
    cell_map = {}

    # 1. Inner citadel (columns from z=0 up to zmax, repaired every wave)
    for x in range(24):
        for y in range(24):
            dx = max(0, 11 - x, x - 12)
            dy = max(0, 11 - y, y - 12)
            d = max(dx, dy)
            if d == 0:
                for z in range(2, roof_z + 1):
                    mat = "iron" if (inner_iron_roof and z == 2) else cit_mat
                    cell_map[(x, y, z)] = mat
            elif d <= citadel_d:
                ztop = citadel_z if isinstance(citadel_z, int) else citadel_z[d]
                for z in range(0, ztop + 1):
                    mat = "iron" if (inner_iron_z0 and d == 1 and z == 0) else cit_mat
                    cell_map[(x, y, z)] = mat

    # Optional overhang at d = citadel_d + 1 (not touching z=0..1!)
    if overhang_d2_z is not None:
        od = citadel_d + 1
        zlo, zhi = overhang_d2_z
        for x in range(24):
            for y in range(24):
                dx = max(0, 11 - x, x - 12)
                dy = max(0, 11 - y, y - 12)
                if max(dx, dy) == od and min(dx, dy) <= citadel_d:
                    for z in range(zlo, zhi + 1):
                        cell_map[(x, y, z)] = cit_mat

    # 2. Anti-ram belt at z=0
    for d in ram_rings:
        for x in range(24):
            for y in range(24):
                dx = max(0, 11 - x, x - 12)
                dy = max(0, 11 - y, y - 12)
                if max(dx, dy) == d:
                    if ram_checker and ((x + y) % 2 == 1):
                        continue
                    if (x, y, 0) not in cell_map:
                        # Firebreak: every 4th cell stone if wood and d <= 7
                        cell_map[(x, y, 0)] = ram_mat

    # Order blocks by priority: inner d first, bottom z first!
    items = []
    for (x, y, z), mat in cell_map.items():
        dx = max(0, 11 - x, x - 12)
        dy = max(0, 11 - y, y - 12)
        d = max(dx, dy)
        items.append((d, dx + dy, z, x, y, mat))
    items.sort()
    blocks = [{"x": x, "y": y, "z": z, "type": mat} for (_, _, z, x, y, mat) in items]
    cost = sum(COST[TYPE_MAP[b["type"]]] for b in blocks)
    return blocks, cost

configs = [
    # Pure stone citadels of various shapes
    ("cit d=1 z=3 roof=4 stone + ram 5..9 wood", dict(citadel_d=1, citadel_z=3, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood")),
    ("cit d=1 z=3 roof=4 stone + ram 5..8 stone", dict(citadel_d=1, citadel_z=3, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8), ram_mat="stone")),
    ("cit d=1 z=3 roof=4 iron_z0 + ram 5..9 wood", dict(citadel_d=1, citadel_z=3, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood", inner_iron_z0=True)),
    ("cit d=2 z={1:3,2:3} roof=4 stone + ram 6..9 wood", dict(citadel_d=2, citadel_z={1:3,2:3}, roof_z=4, cit_mat="stone", ram_rings=(6,7,8,9), ram_mat="wood")),
    ("cit d=2 z={1:4,2:3} roof=4 stone + ram 5..9 wood", dict(citadel_d=2, citadel_z={1:4,2:3}, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood")),
    ("cit d=2 z={1:3,2:2} roof=3 stone + ram 5..9 wood", dict(citadel_d=2, citadel_z={1:3,2:2}, roof_z=3, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood")),
    ("cit d=2 z={1:3,2:3} roof=4 iron_z0 + ram 5..9 wood", dict(citadel_d=2, citadel_z={1:3,2:3}, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood", inner_iron_z0=True)),
    ("cit d=2 z={1:3,2:3} roof=4 iron_z0&roof + ram 5..9 wood", dict(citadel_d=2, citadel_z={1:3,2:3}, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood", inner_iron_z0=True, inner_iron_roof=True)),
    ("cit d=1 z=4 roof=4 iron_all + ram 5..9 wood", dict(citadel_d=1, citadel_z=3, roof_z=3, cit_mat="iron", ram_rings=(5,6,7,8,9), ram_mat="wood")),
    ("cit d=1 z=3 roof=4 stone + overhang d2(2..3) + ram 5..9 wood", dict(citadel_d=1, citadel_z=3, roof_z=4, cit_mat="stone", ram_rings=(5,6,7,8,9), ram_mat="wood", overhang_d2_z=(2,3))),
    ("cit d=3 z={1:4,2:4,3:3} roof=5 stone", dict(citadel_d=3, citadel_z={1:4,2:4,3:3}, roof_z=5, cit_mat="stone")),
    ("cit d=3 z={1:3,2:3,3:2} roof=4 stone + ram 6..9 wood", dict(citadel_d=3, citadel_z={1:3,2:3,3:2}, roof_z=4, cit_mat="stone", ram_rings=(6,7,8,9), ram_mat="wood")),
]

for name, kw in configs:
    blocks, cost = make_fort(**kw)
    if cost > 1000:
        print(f"[OVER {cost}] {name}")
        continue
    mean, se = eval_blocks(blocks, sieges, NS)
    print(f"{mean:6.3f} +- {se:.3f} | cost={cost:4d} n={len(blocks):3d} | {name}")
