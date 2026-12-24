import math
from sim_wrapper import lib, validate, evaluate, save_fort

lib.init_bank(1000, 987654321)

def sort_repair_order(blocks):
    # Repair bottom-to-top (z ascending)!
    # Within z=0: repair inner ram rings closest to core FIRST!
    # Within z>=2: repair core & inner dome closest to core FIRST!
    def key(b):
        dist = math.hypot(b["x"] + 0.5 - 12.0, b["y"] + 0.5 - 12.0)
        return (b["z"], dist, b["x"], b["y"])
    return sorted(blocks, key=key)

def dedup(blocks):
    seen = {}
    for b in blocks:
        x, y, z = b["x"], b["y"], b["z"]
        if x in (11,12) and y in (11,12) and z in (0,1): continue
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14: continue
        if 0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10:
            seen[(x,y,z)] = b
    return sort_repair_order(list(seen.values()))

def build_iron_shelf_fort(
    ram_r_outer=10.5,
    ram_r_stone=6.0,
    ram_checker_wood=True,
    w8_h=3,           # repairable shield wall at 8/15 perimeter (only where supporting/shielding!)
    w8_span=2,        # y in 12-span .. 11+span on each of 4 sides (span=2 -> 10..13, span=3 -> 9..14, span=4 -> 8..15)
    shelf_corners=True,
    shelf_type="iron",
    h_core=5,         # 11..12 z=2..2+h_core-1
    h_ring10=4,       # 10..13 ring z=2..2+h_ring10-1
    h_ring9=2,        # 9..14 ring z=2..2+h_ring9-1
    upper_mat="stone", # "stone" or "checker" (3D wood/stone checker under stone skin!)
):
    blocks = []

    # 1. z=0 Ram shield (100% ground repairable!)
    for x in range(24):
        for y in range(24):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            d = math.hypot(x + 0.5 - 12.0, y + 0.5 - 12.0)
            if d <= ram_r_outer:
                if d <= ram_r_stone:
                    t = "stone"
                else:
                    if ram_checker_wood:
                        # Checkerboard wood + stone firebreaks or disconnected wood!
                        #Wait: at z=0, if (x+y)%2==0 is wood and (x+y)%2==1 is empty or stone?
                        # No, empty gaps would let rams slip through! If all wood, fire burns at most 8 coins;
                        # what if every 3rd cell is stone or all wood? Let's test both!
                        t = "wood"
                    else:
                        t = "stone"
                blocks.append({"x": x, "y": y, "z": 0, "type": t})

    # 2. Ground-supported repairable pillars/shield at x=8/15 and y=8/15
    lo_s = 12 - w8_span
    hi_s = 11 + w8_span
    for s in range(lo_s, hi_s + 1):
        for (px, py) in [(8, s), (15, s), (s, 8), (s, 15)]:
            blocks.append({"x": px, "y": py, "z": 0, "type": "stone"})
            for z in range(1, w8_h):
                blocks.append({"x": px, "y": py, "z": z, "type": "stone"})

    # 3. z=1 Cantilever shelf (iron so it survives and keeps everything above z>=2 repairable!)
    # Orthogonal arms: (9, 11..12), (10, 11..12), etc.
    # If shelf_corners: also (9, 10), (10, 10), (10, 9) etc. (supported from (8,10,1) and (10,8,1))
    c_span = 2 if shelf_corners else 1  # 1 -> 11..12 (16 cells), 2 -> 10..13 (24 cells)
    c_lo, c_hi = 12 - c_span, 11 + c_span
    for s in range(c_lo, c_hi + 1):
        # Need pillar at 8 and 15 for s!
        for (px, py) in [(8, s), (15, s), (s, 8), (s, 15)]:
            blocks.append({"x": px, "y": py, "z": 0, "type": "stone"})
            blocks.append({"x": px, "y": py, "z": 1, "type": "stone"})
        for step_x in (9, 10, 13, 14):
            if not (step_x in (11, 12) and s in (11, 12)):
                blocks.append({"x": step_x, "y": s, "z": 1, "type": shelf_type})
                blocks.append({"x": s, "y": step_x, "z": 1, "type": shelf_type})

    def pick_mat(x, y, z, z_top, r_outer):
        if upper_mat == "stone":
            return "stone"
        elif upper_mat == "wood_core":
            # Outer skin stone (blocks fire pots!), interior wood!
            is_top = (z == z_top)
            is_side = r_outer
            if is_top or is_side:
                return "stone"
            return "wood"
        elif upper_mat == "checker_core":
            is_top = (z == z_top)
            if is_top or r_outer:
                return "stone"
            return "wood" if ((x + y + z) % 2 == 0) else "stone"
        return "stone"

    # 4. Upper repairable dome sitting on core + iron shelf!
    # 9..14 ring (only where z=1 shelf exists below it!)
    shelf_xy = {(b["x"], b["y"]) for b in blocks if b["z"] == 1}
    for z in range(2, 2 + h_ring9):
        for x in range(9, 15):
            for y in range(9, 15):
                if 10 <= x <= 13 and 10 <= y <= 13: continue
                if (x, y) not in shelf_xy: continue
                blocks.append({"x": x, "y": y, "z": z, "type": pick_mat(x, y, z, 2 + h_ring9 - 1, True)})

    # 10..13 ring
    for z in range(2, 2 + h_ring10):
        for x in range(10, 14):
            for y in range(10, 14):
                if x in (11, 12) and y in (11, 12): continue
                if (x, y) not in shelf_xy: continue
                is_outer = (z >= 2 + h_ring9)
                blocks.append({"x": x, "y": y, "z": z, "type": pick_mat(x, y, z, 2 + h_ring10 - 1, is_outer)})

    # 11..12 core column
    for z in range(2, 2 + h_core):
        for x in (11, 12):
            for y in (11, 12):
                is_outer = (z >= 2 + h_ring10)
                blocks.append({"x": x, "y": y, "z": z, "type": pick_mat(x, y, z, 2 + h_core - 1, is_outer)})

    return dedup(blocks)

best = (-1, None, "")
for shelf_t in ["iron", "stone"]:
    for corners in [False, True]:
        for w8_h, w8_sp in [(2, 2), (3, 2), (3, 3)]:
            for ram_ro, ram_rs in [(9.5, 5.5), (10.5, 5.5), (11.5, 5.5), (11.5, 6.5)]:
                for hc, h10, h9 in [(4, 3, 1), (5, 4, 2), (6, 4, 2)]:
                    for umat in ["stone", "wood_core", "checker_core"]:
                        blks = build_iron_shelf_fort(
                            ram_r_outer=ram_ro, ram_r_stone=ram_rs,
                            w8_h=w8_h, w8_span=w8_sp,
                            shelf_corners=corners, shelf_type=shelf_t,
                            h_core=hc, h_ring10=h10, h_ring9=h9,
                            upper_mat=umat,
                        )
                        rc, msg, cost = validate(blks)
                        if rc == 0 and cost <= 900:
                            sc = evaluate(blks, 400)
                            if sc > best[0]:
                                sc1000 = evaluate(blks, 1000)
                                if sc1000 > best[0]:
                                    desc = f"shelf=({shelf_t},corn={corners}) w8=({w8_h},{w8_sp}) ram=({ram_ro},{ram_rs}) h=({hc},{h10},{h9}) mat={umat} cost={cost} res={1000-cost}"
                                    best = (sc1000, blks, desc)
                                    print(f"BEST {sc1000:6.3f} | {desc}", flush=True)
