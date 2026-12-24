import sim_lib

sim_lib.init_sieges(500, 42)


def test_wood_and_repair(zw=7, zc=6, wall_mat=1, outer_stone_skin=False, ram_rings=(4, 5, 6, 7, 8, 9), ram_mat=1, checkerboard=False, roof_mat=0):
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

    # Core pillar first (highest repair priority!)
    for z in range(2, zc):
        for x in (11, 12):
            for y in (11, 12):
                t = 2 if (checkerboard and (x + y + z) % 2 == 0) else wall_mat
                add(x, y, z, t)

    if roof_mat:
        for z in range(2, 5):
            for x in range(10, 14):
                for y in range(10, 14):
                    add(x, y, z, roof_mat)

    # Inner wall d=3 (8..15 border)
    lo, hi = 8, 15
    for z in range(0, zw):
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    t = wall_mat
                    if checkerboard and (x + y + z) % 2 == 0:
                        t = 2
                    add(x, y, z, t)

    if outer_stone_skin:
        lo2, hi2 = 7, 16
        for z in range(0, zw):
            for x in range(lo2, hi2 + 1):
                for y in range(lo2, hi2 + 1):
                    if x in (lo2, hi2) or y in (lo2, hi2):
                        add(x, y, z, 2)

    # Ram rings at z=0
    for d in ram_rings:
        rlo, rhi = 11 - d, 12 + d
        for x in range(rlo, rhi + 1):
            for y in range(rlo, rhi + 1):
                if x in (rlo, rhi) or y in (rlo, rhi):
                    add(x, y, 0, ram_mat)

    c = sim_lib.total_cost(blocks)
    v = sim_lib.validate(blocks)
    if v != 0 or c > 1000:
        return c, v, -1.0, blocks
    avg = sim_lib.evaluate(blocks, 500)
    return c, v, avg, blocks


for wall_mat in [1, 2]:
    for cb in ([False, True] if wall_mat == 1 else [False]):
        for roof_mat in [0, 1, 2]:
            for zw in [6, 7, 8]:
                for nr in [6, 8]:
                    rings = tuple(range(4, 4 + nr))
                    c, v, avg, _ = test_wood_and_repair(zw=zw, zc=7, wall_mat=wall_mat, ram_rings=rings, ram_mat=1, checkerboard=cb, roof_mat=roof_mat)
                    if v == 0 and avg > 7.5:
                        print(f"wmat={wall_mat} cb={cb} roof={roof_mat} zw={zw} rings=4..{3+nr} cost={c} (rep={1000-c}) -> {avg:.2f}")
