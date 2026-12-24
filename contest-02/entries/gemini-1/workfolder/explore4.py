import sim_lib

sim_lib.init_sieges(200, 42)


def test_multilayer(layers_d, mat=1, outer_stone=False, inner_bunker_mat=0, ram_d=9, z_profile="cone"):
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

    # 1. Core top column z=2..8 (repairable!)
    for z in range(2, 9):
        for x in (11, 12):
            for y in (11, 12):
                add(x, y, z, 2 if outer_stone and z == 8 else mat)

    # 2. Repairable walls from inner d=3 outward!
    # Wait: how high does ring d need to be to block rays to core [11,13]x[11,13]x[0,2]?
    # At distance d from core, max ray height to core side (z=2 at d=0):
    # Wait: core top is ALREADY covered by z=2..8 on (11..12,11..12)!
    # What if we ALSO cover d=1,2? Wait: without d=1,2, a steep ray to (13, 12, 1.9) has slope -2.5:
    # At d=1 (x=13): z up to 4.5. At d=2 (x=14): z up to 7.0. At d=3 (x=15): z up to 9.0!
    for idx_l, d in enumerate(layers_d):
        lo, hi = 11 - d, 12 + d
        is_outer = (idx_l == len(layers_d) - 1)
        if z_profile == "tall":
            zmax = min(10, 5 + d)  # wait: steeper rays are HIGHER further out!
        elif z_profile == "full":
            zmax = 9
        else:
            zmax = 8
        for z in range(0, zmax):
            for x in range(lo, hi + 1):
                for y in range(lo, hi + 1):
                    if x in (lo, hi) or y in (lo, hi):
                        # Corner trimming! Corners of a large square (e.g. (7,7)) are much further from (11..12,11..12)
                        dx = max(0, 11 - x, x - 12)
                        dy = max(0, 11 - y, y - 12)
                        # Euclidean distance from core!
                        import math
                        dist = math.hypot(dx, dy)
                        if z > 0 and dist > d + 1.2:
                            continue
                        t = 2 if (outer_stone and (is_outer or z == zmax - 1)) else mat
                        add(x, y, z, t)

    # 3. Optional inner overhang bunker at d=1,2 (z=1..5)
    if inner_bunker_mat:
        for z in range(1, 6):
            for d in (2, 1):
                lo, hi = 11 - d, 12 + d
                for x in range(lo, hi + 1):
                    for y in range(lo, hi + 1):
                        if x in (lo, hi) or y in (lo, hi):
                            add(x, y, z, inner_bunker_mat)

    # 4. Ram rings at z=0
    for d in range(max(layers_d) + 1, ram_d + 1):
        lo, hi = 11 - d, 12 + d
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    add(x, y, 0, 1)

    c = sim_lib.total_cost(blocks)
    v = sim_lib.validate(blocks)
    if v != 0 or c > 1000:
        return c, v, -1.0, blocks
    avg = sim_lib.evaluate(blocks, 200)
    return c, v, avg, blocks


best = (0, None, "")
for layers in [(3, 4), (3, 4, 5), (3, 4, 5, 6)]:
    for mat in [1, 2]:
        for ostone in [False, True]:
            for bunker in [0, 1, 2]:
                for zprof in ["cone", "full"]:
                    c, v, avg, blk = test_multilayer(layers, mat, ostone, bunker, 9, zprof)
                    if v == 0 and avg > 5.0:
                        desc = f"L={layers} mat={mat} ost={ostone} bnk={bunker} zp={zprof} cost={c}(rep={1000-c})"
                        print(f"{desc} -> {avg:.2f}")
                        if avg > best[0]:
                            best = (avg, blk, desc)

print("BEST:", best[0], best[2])
if best[1]:
    sim_lib.save_fort(best[1], "fort.json")
    print("Saved fort.json!")
