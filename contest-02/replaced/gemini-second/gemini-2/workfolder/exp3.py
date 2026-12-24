import json
import sim

sieges = [sim.generate_siege(3000 + i) for i in range(200)]

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def l1_dist_core(x, y):
    return max(11 - x, 0, x - 12) + max(11 - y, 0, y - 12)

def build_bunker(z1_r1_tp="iron", z1_r2_tp="stone", r0_h=5, r1_h=4, r2_h=4, r3_h=3, ram_l1=8, ram_outer_wood=()):
    # Strict z-order bottom-to-top (z=0, then z=1, then z=2, ...) so repair walk rebuilds whole columns in 1 pass!
    # Within each z, prioritize inner rings (r=0, r=1, r=2, r=3, r>=4) so scarce late-game coins repair core shield first!
    cell_map = {}

    # 1. Core tower r=0: z = 2 .. 1+r0_h (directly on core -> z=2 always repairable!)
    for z in range(2, 2 + r0_h):
        for x in (11, 12):
            for y in (11, 12):
                cell_map[(x, y, z)] = "stone"

    # 2. r=3 ground support ring (or subset: all cells of r=3 with l1 <= 5, i.e. 24 cells excluding 4 corners (8,8) etc.)
    for x in range(8, 16):
        for y in range(8, 16):
            if ring_of(x, y) == 3 and l1_dist_core(x, y) <= 5:
                for z in range(0, r3_h):
                    cell_map[(x, y, z)] = "stone"

    # 3. r=2 cantilever floor at z=1 (exclude 4 corners (9,9) if l1<=3, or include l1<=3 which is 16 cells!)
    # Wait: check which r=1 cells need which r=2 cells at z=1:
    # r=1 has 12 cells: 8 orthogonal (l1=1) + 4 corners (10,10) (l1=2).
    # (10,10,1) is 1 step from (9,10,1) which is 1 step from (8,10,1) (in r=3, l1=4)!
    # So r=2 ONLY needs the 16 cells with ring==2 and l1 <= 3 (excludes (9,9),(9,14),(14,9),(14,14))!
    for x in range(9, 15):
        for y in range(9, 15):
            if ring_of(x, y) == 2 and l1_dist_core(x, y) <= 3:
                if z1_r2_tp:
                    cell_map[(x, y, 1)] = z1_r2_tp
                for z in range(2, 1 + r2_h):
                    cell_map[(x, y, z)] = "stone"

    # 4. r=1 inner bunker directly around core: z = 1 .. r1_h
    for x in range(10, 14):
        for y in range(10, 14):
            if ring_of(x, y) == 1:
                if z1_r1_tp:
                    cell_map[(x, y, 1)] = z1_r1_tp
                for z in range(2, 1 + r1_h):
                    cell_map[(x, y, z)] = "stone"

    # 5. z=0 L1 diamond stone ram shield
    for x in range(24):
        for y in range(24):
            r = ring_of(x, y)
            d1 = l1_dist_core(x, y)
            if r >= 3 and d1 <= ram_l1 and (x, y, 0) not in cell_map:
                cell_map[(x, y, 0)] = "stone"

    # 6. Optional outer z=0 wood rings/diamonds
    for d1_w in ram_outer_wood:
        for x in range(24):
            for y in range(24):
                r = ring_of(x, y)
                d1 = l1_dist_core(x, y)
                if r >= 6 and d1 == d1_w and (x, y, 0) not in cell_map:
                    # Checkerboard or full? Let's test full L1 ring (note L1==const cells ONLY touch diagonally, ZERO shared faces!!)
                    cell_map[(x, y, 0)] = "wood"

    # WAIT A SECOND! Look at that comment we just wrote:
    # Cells with l1_dist_core(x, y) == K (outside the orthogonal cross x in 11..12 or y in 11..12) only touch DIAGONALLY!
    # Let's sort blocks: column priority first? NO: if we sort by (column_priority, z), then within every column z goes 0,1,2,3...
    # AND high-priority inner columns get ALL their z levels repaired before outer columns spend the last coins!!
    cols = {}
    for (x, y, z), tp in cell_map.items():
        cols.setdefault((x, y), []).append((z, tp))

    def col_prio(xy):
        x, y = xy
        return (ring_of(x, y), l1_dist_core(x, y), x, y)

    blocks = []
    for (x, y) in sorted(cols.keys(), key=col_prio):
        for z, tp in sorted(cols[(x, y)]):
            blocks.append({"x": x, "y": y, "z": z, "type": tp})
    return blocks

tests = [
    ("bunk_stone_z1_l7", lambda: build_bunker("stone", "stone", 4, 4, 3, 3, 7)),
    ("bunk_stone_z1_l8", lambda: build_bunker("stone", "stone", 4, 4, 3, 3, 8)),
    ("bunk_iron1_st2_l7", lambda: build_bunker("iron", "stone", 4, 4, 3, 3, 7)),
    ("bunk_iron1_st2_l8", lambda: build_bunker("iron", "stone", 4, 4, 3, 3, 8)),
    ("bunk_st_tall_l8",   lambda: build_bunker("stone", "stone", 5, 5, 4, 3, 8)),
    ("bunk_st_l7_w9_11",  lambda: build_bunker("stone", "stone", 4, 4, 3, 3, 7, (9, 10, 11))),
    ("bunk_st_lean_l6_w", lambda: build_bunker("stone", "stone", 3, 3, 2, 2, 6, (7, 8, 9, 10))),
]

for name, fn in tests:
    try:
        b = fn()
        mean, se, cost, stats, _ = sim.evaluate_fort(b, sieges)
        print(f"{name:22s}: blk={len(b):3d} cost={cost:4d} res={1000-cost:4d} | mean={mean:.3f} +- {se:.3f} | {stats}")
    except Exception as e:
        print(f"{name:22s}: ERROR {e}")
