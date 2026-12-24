import json
import sim

sieges = [sim.generate_siege(3000 + i) for i in range(200)]

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def l1_dist_core(x, y):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return dx + dy

def add_ram_belt_stone(blocks, max_l1=7, min_r=3, tp="stone"):
    # Add z=0 blocks where ring >= min_r and l1_dist_core <= max_l1
    used = {(b["x"], b["y"], b["z"]) for b in blocks}
    # Sort from inner to outer for repair priority!
    cells = []
    for x in range(24):
        for y in range(24):
            r = ring_of(x, y)
            d1 = l1_dist_core(x, y)
            if r >= min_r and d1 <= max_l1 and (x, y, 0) not in used:
                cells.append((d1, r, x, y))
    cells.sort()
    for _, _, x, y in cells:
        blocks.append({"x": x, "y": y, "z": 0, "type": tp})

def fort_repairable_r3(wall_h=5, core_h=5, ram_l1=8, outer_wood_rings=()):
    blocks = []
    # 1. Core cap tower (100% repairable!)
    for z in range(2, 2 + core_h):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # 2. r=3 wall (100% repairable! Ordered z=0..wall_h-1)
    # Put orthogonal faces (d1 <= 4) before corners (d1 == 5,6) for repair priority!
    r3_xy = [(l1_dist_core(x, y), x, y) for x in range(8, 16) for y in range(8, 16) if ring_of(x, y) == 3]
    r3_xy.sort()
    for z in range(0, wall_h):
        for _, x, y in r3_xy:
            blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # 3. L1 diamond stone ram belt at z=0
    add_ram_belt_stone(blocks, max_l1=ram_l1, min_r=4, tp="stone")
    # 4. Optional outer non-adjacent wood rings at z=0
    used = {(b["x"], b["y"], b["z"]) for b in blocks}
    for r in outer_wood_rings:
        for x in range(24):
            for y in range(24):
                if ring_of(x, y) == r and (x, y, 0) not in used:
                    blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    return blocks

def fort_iron_collar_plus_ram(collar_z1=True, roof_h=3, ram_l1=8):
    blocks = []
    # 1. Core top z=2 iron (supports r=1 z=2 collar!), z=3..2+roof_h stone
    for x in (11, 12):
        for y in (11, 12):
            blocks.append({"x": x, "y": y, "z": 2, "type": "iron"})
    for z in range(3, 2 + roof_h + 1):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    if collar_z1:
        # 4 minimal 2-wide pillars at r=3 orthogonal midpoints: (8,11..12), (15,11..12), (11..12,8), (11..12,15)
        pillars = [(8,11),(8,12),(15,11),(15,12),(11,8),(12,8),(11,15),(12,15),
                   (8,10),(8,13),(15,10),(15,13),(10,8),(13,8),(10,15),(13,15)]
        for z in (0, 1):
            for x, y in pillars:
                blocks.append({"x": x, "y": y, "z": z, "type": "stone" if z == 0 else "iron"})
        # Bridge r=2 at z=1 (only the 12 cells needed to reach r=1!)
        r2_bridge = [(9,10),(9,11),(9,12),(9,13),(14,10),(14,11),(14,12),(14,13),
                     (10,9),(11,9),(12,9),(13,9),(10,14),(11,14),(12,14),(13,14)]
        for x, y in r2_bridge:
            blocks.append({"x": x, "y": y, "z": 1, "type": "iron"})
        # r=1 collar at z=1 (12 cells right around core!)
        for x in range(10, 14):
            for y in range(10, 14):
                if ring_of(x, y) == 1:
                    blocks.append({"x": x, "y": y, "z": 1, "type": "iron"})
        # Above r=1 z=1 iron, z=2,3,4 can be STONE and ARE REPAIRABLE as long as z=1 iron stands!!
        for z in range(2, 2 + roof_h):
            for x in range(10, 14):
                for y in range(10, 14):
                    if ring_of(x, y) == 1:
                        blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
        # Also stone above r2_bridge at z=2,3 to protect the r2 iron bridge from above!
        for z in (2, 3):
            for x, y in r2_bridge:
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    else:
        # No z=1 collar: only z=2 iron collar at r=1 (12*14 = 168 coins!) + stone z=3..4 above it, PLUS r=3 wall z=0..3!
        for x in range(10, 14):
            for y in range(10, 14):
                if ring_of(x, y) == 1:
                    blocks.append({"x": x, "y": y, "z": 2, "type": "iron"})
        for z in range(3, 2 + roof_h):
            for x in range(10, 14):
                for y in range(10, 14):
                    if ring_of(x, y) == 1:
                        blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
        # Plus r=3 wall z=0..3 (repairable!) to block low side boulders!
        r3_xy = [(l1_dist_core(x, y), x, y) for x in range(8, 16) for y in range(8, 16) if ring_of(x, y) == 3]
        r3_xy.sort()
        for z in range(0, 4):
            for _, x, y in r3_xy:
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    # Add L1 stone ram belt at z=0
    add_ram_belt_stone(blocks, max_l1=ram_l1, min_r=3, tp="stone")
    return blocks

configs = [
    ("rep_h4_c3_l7", lambda: fort_repairable_r3(4, 3, 7)),
    ("rep_h5_c3_l7", lambda: fort_repairable_r3(5, 3, 7)),
    ("rep_h5_c4_l8", lambda: fort_repairable_r3(5, 4, 8)),
    ("rep_h6_c3_l8", lambda: fort_repairable_r3(6, 3, 8)),
    ("rep_h5_c3_l6_w8_10", lambda: fort_repairable_r3(5, 3, 6, (8, 10))),
    ("collar_z2_r3h4_l7", lambda: fort_iron_collar_plus_ram(False, 3, 7)),
    ("collar_z2_r3h4_l8", lambda: fort_iron_collar_plus_ram(False, 2, 8)),
]

for name, fn in configs:
    try:
        b = fn()
        mean, se, cost, stats, _ = sim.evaluate_fort(b, sieges)
        print(f"{name:22s}: blk={len(b):3d} cost={cost:4d} res={1000-cost:4d} | mean={mean:.3f} +- {se:.3f} | {stats}")
    except Exception as e:
        print(f"{name:22s}: ERROR {e}")
