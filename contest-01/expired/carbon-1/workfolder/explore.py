import sim_py

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def ring_r(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def manhattan_core(x, y):
    return max(11 - x, 0, x - 12) + max(11 - y, 0, y - 12)

def run_design(name, blocks):
    rc, msg, cost = sim_py.validate(blocks)
    if rc != 0:
        print(f"{name:35s} | INVALID: {msg} (cost={cost}, n={len(blocks)})")
        return
    mean, se, sc = sim_py.evaluate(blocks, nruns=400, seed=1000)
    print(f"{name:35s} | cost={cost:4d} n={len(blocks):3d} | avg={mean:6.3f} +- {se:.3f} | min={min(sc):2d} max={max(sc):2d}")

# Design 1: Tight r=0..1 tower + z=0 ram stopper rings
def d1(h_r0=6, h_r1=4, ram_type="stone", ram_max_r=8):
    blocks = []
    # Core roof tower first (z ascending!)
    for z in range(2, h_r0 + 1):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # r=1 shell (z ascending!)
    for z in range(0, h_r1 + 1):
        for x in range(10, 14):
            for y in range(10, 14):
                if is_core(x, y, z) or (x in (11,12) and y in (11,12)): continue
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # z=0 ram barrier
    for r in range(2, ram_max_r + 1):
        for x in range(24):
            for y in range(24):
                if ring_r(x, y) == r:
                    t = ram_type if r <= 5 else "wood"
                    blocks.append({"x": x, "y": y, "z": 0, "type": t})
    return blocks

# Design 2: Cross-arm stone + wood checkerboard at z=0, plus r=0..1 shell (with/without corners, iron inner)
def d2(h_r0=6, h_r1_face=4, h_r1_corner=3, inner_iron=False, h_r2_face=0):
    blocks = []
    # Priority 1: immediate core protection (r=0 z=2..h_r0 and r=1 z=0..h_r1)
    for z in range(0, max(h_r0, h_r1_face, h_r2_face) + 1):
        # r=0
        if 2 <= z <= h_r0:
            for x in (11, 12):
                for y in (11, 12):
                    t = "iron" if (inner_iron and z == 2) else "stone"
                    blocks.append({"x": x, "y": y, "z": z, "type": t})
        # r=1 faces (manhattan == 1)
        for x in range(10, 14):
            for y in range(10, 14):
                if ring_r(x, y) == 1 and manhattan_core(x, y) == 1 and z <= h_r1_face:
                    t = "iron" if (inner_iron and z <= 1) else "stone"
                    blocks.append({"x": x, "y": y, "z": z, "type": t})
        # r=1 corners (manhattan == 2)
        for x in range(10, 14):
            for y in range(10, 14):
                if ring_r(x, y) == 1 and manhattan_core(x, y) == 2 and z <= h_r1_corner:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
        # r=2 faces
        if h_r2_face > 0 and z <= h_r2_face:
            for x in range(9, 15):
                for y in range(9, 15):
                    if ring_r(x, y) == 2 and (x in (10,11,12,13) or y in (10,11,12,13)):
                        blocks.append({"x": x, "y": y, "z": z, "type": "stone"})
    # Priority 2: z=0 ram field in r=5..10 (far enough from waste boulders!)
    for r in range(5, 11):
        for x in range(24):
            for y in range(24):
                if ring_r(x, y) != r: continue
                in_cross = (10 <= x <= 13) or (10 <= y <= 13)
                if in_cross:
                    t = "stone" if r <= 8 else "wood"
                    blocks.append({"x": x, "y": y, "z": 0, "type": t})
                else:
                    # isolated / checkerboard wood so fire never spreads!
                    if (x + y) % 2 == 0 or r >= 9:
                        blocks.append({"x": x, "y": y, "z": 0, "type": "wood"})
    return blocks

for h0, h1 in [(4, 3), (5, 4), (6, 4), (7, 5)]:
    run_design(f"d1(h0={h0},h1={h1})", d1(h0, h1, "wood", 9))

for args in [
    (5, 3, 2, False, 0),
    (6, 4, 3, False, 0),
    (6, 4, 3, True, 0),
    (6, 4, 3, False, 3),
    (7, 5, 4, False, 4),
    (7, 5, 4, True, 3),
]:
    run_design(f"d2{args}", d2(*args))
