import sim_lib

sim_lib.init_sieges(500, 42)


def test_design(zw=8, zc=6, wall_mat=2, ram_rings=(4, 5, 6, 7, 8, 9), ram_mat=1, roof=True):
    blocks = []
    seen = set()

    def add(x, y, z, t):
        if (x, y, z) in seen:
            return
        if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
            return
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return
        if not (0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10):
            return
        seen.add((x, y, z))
        blocks.append((x, y, z, t))

    # 1. Core top column + optional overhang roof at z >= 2
    for z in range(2, zc):
        for x in (11, 12):
            for y in (11, 12):
                add(x, y, z, 2)

    if roof:
        # 1-step and 2-step umbrella around core at z=2..4? Note: overhangs don't repair if broken,
        # unless stacked on z=2 overhang that survives. Let's test with and without!
        for z in range(2, 5):
            for x in range(10, 14):
                for y in range(10, 14):
                    add(x, y, z, 2)

    # 2. Inner ground wall at d=3 (x,y in 8..15 border), bottom-up!
    lo, hi = 8, 15
    for z in range(0, zw):
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    add(x, y, z, 2 if z == 0 else wall_mat)

    # 3. z=0 ram stopper rings!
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


for roof in [False, True]:
    for zw in [6, 7, 8, 9]:
        for ram_mat in [1, 2]:
            for nrings in [3, 5, 6]:
                rings = tuple(range(4, 4 + nrings))
                c, v, avg, _ = test_design(zw=zw, zc=6, wall_mat=2, ram_rings=rings, ram_mat=ram_mat, roof=roof)
                if v == 0:
                    print(f"roof={roof} zw={zw} ram_mat={ram_mat} rings=4..{3+nrings} cost={c} -> {avg:.2f}")
