import json
import sim

sieges = [sim.generate_siege(2000 + i) for i in range(200)]

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def make_fort_v1():
    # Concept 1: Pure repairable columns!
    # - Core cap tower: r=0 (11..12, 11..12), z=2..6 stone
    # - r=3 (border of 8..15, 28 cells/layer): z=0..5 stone (100% ground-supported & repairable, stops rams + low/mid boulders!)
    # - r=4 (border of 7..16, 36 cells): z=0 stone (extra ram layer)
    blocks = []
    # Core cap first (highest repair priority!)
    for z in range(2, 7):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # r=3 wall z=0..5
    for z in range(0, 6):
        for x in range(8, 16):
            for y in range(8, 16):
                if ring_of(x, y) == 3:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # r=4 ram ring z=0
    for x in range(7, 17):
        for y in range(7, 17):
            if ring_of(x, y) == 4:
                blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})
    return blocks

def make_fort_v2():
    # Concept 2: Core cap + r=1,2 overhang canopy at z=2..4 (iron base at z=2, stone above) + outer z=0 ram rings at r=6,7,8!
    blocks = []
    # Core cap z=2..6
    for z in range(2, 7):
        for x in (11, 12):
            for y in (11, 12):
                tp = "iron" if z == 2 else "stone"
                blocks.append({"x": x, "y": y, "z": z, "type": tp})
    # r=3 wall z=0..4 (only orthogonal faces or full r=3)
    for z in range(0, 5):
        for x in range(8, 16):
            for y in range(8, 16):
                if ring_of(x, y) == 3:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # Outer wood checkerboard/separated ram rings at z=0, r=6,8,9
    for r in (6, 8, 9):
        for x in range(24):
            for y in range(24):
                if ring_of(x, y) == r:
                    blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    return blocks

def make_fort_v3():
    # Tight core-hugging design:
    # 1) Core tower z=2..5 stone
    # 2) Iron cantilever ring r=1 at z=2 (supported by core top z=2!) + stone z=3..4 on r=1
    # 3) Iron cantilever ring r=1 at z=1? Wait: r=1 at z=1 needs r=2 at z=1 and r=3 at z=0..1!
    # Instead, what if r=3 has z=0..4 stone, PLUS outer ram rings at r=5,6 stone?
    blocks = []
    for z in range(2, 6):
        for x in (11, 12):
            for y in (11, 12):
                tp = "iron" if z == 2 else "stone"
                blocks.append({"x": x, "y": y, "z": z, "type": tp})
    # r=1 overhang at z=2 (iron) + z=3,4 (stone)
    for x in range(10, 14):
        for y in range(10, 14):
            if ring_of(x, y) == 1:
                blocks.append({"x": x, "y": y, "z": 2, "type": "iron"})
    for z in (3, 4):
        for x in range(10, 14):
            for y in range(10, 14):
                if ring_of(x, y) == 1:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # r=3 ground wall z=0..3 stone (catches shallow side boulders + rams!)
    for z in range(0, 4):
        for x in range(8, 16):
            for y in range(8, 16):
                if ring_of(x, y) == 3:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # r=5 z=0 stone + r=7,9 z=0 wood
    for x in range(24):
        for y in range(24):
            if ring_of(x, y) == 5:
                blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})
    for r in (7, 9):
        for x in range(24):
            for y in range(24):
                if ring_of(x, y) == r:
                    blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    return blocks

for name, fn in [("v1_r3wall", make_fort_v1), ("v2_r3_plus_woodram", make_fort_v2), ("v3_overhang_canopy", make_fort_v3)]:
    b = fn()
    mean, se, cost, stats, _ = sim.evaluate_fort(b, sieges)
    print(f"{name:20s}: blocks={len(b):3d} cost={cost:4d} res={1000-cost:4d} | mean={mean:.3f} +- {se:.3f} | {stats}")
