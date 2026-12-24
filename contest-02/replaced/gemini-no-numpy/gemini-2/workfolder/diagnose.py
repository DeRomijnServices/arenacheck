import math
from sim_wrapper import lib, validate, evaluate, save_fort
from proto_sweep import dedup_blocks

lib.init_bank(1000, 424242)

# Let's test keeping 300-600 coins in reserve for repairs!
# Look how cheap a compact fort + big repair reserve is!
def make_compact(ram_r_max, ram_inner_stone, dome_mode, core_h, cap4_h, cap6_h=0, w8_h=2, z1_mode="stone", mat="stone"):
    blocks = []
    # Circular/octagonal z=0 ram shield around [9..14]^2
    for x in range(24):
        for y in range(24):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            d = math.hypot(x + 0.5 - 12.0, y + 0.5 - 12.0)
            if d <= ram_r_max:
                # Inner ring around 9..14 must also support w8 wall if x in 8..15, y in 8..15
                t = "stone" if d <= ram_inner_stone else "wood"
                blocks.append({"x": x, "y": y, "z": 0, "type": t})

    # Ensure 8..15 perimeter (excluding corners if unneeded, or full 8..15) exists at z=0..w8_h-1 if needed for z1 support
    if w8_h > 0:
        for x in range(8, 16):
            for y in range(8, 16):
                if x in (8, 15) or y in (8, 15):
                    # skip far corners (8,8) etc? Let's keep all 28
                    blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})
                    for z in range(1, w8_h):
                        blocks.append({"x": x, "y": y, "z": z, "type": mat})

    if z1_mode:
        for x in range(9, 15):
            for y in range(9, 15):
                if x in (11, 12) and y in (11, 12):
                    continue
                # Check if only 10..13 + bridges needed!
                if dome_mode == "cross_bridge":
                    # Only bridge orthogonal paths from 8..15 to 10..13!
                    # Wait: (10,10,1) needs 2 steps from (8,10,1) via (9,10,1)!
                    if not (10 <= x <= 13 or 10 <= y <= 13):
                        continue
                blocks.append({"x": x, "y": y, "z": 1, "type": z1_mode})

    for z in range(2, 2 + core_h):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": mat})

    for z in range(2, 2 + cap4_h):
        for x in range(10, 14):
            for y in range(10, 14):
                if x in (11, 12) and y in (11, 12):
                    continue
                blocks.append({"x": x, "y": y, "z": z, "type": mat})

    for z in range(2, 2 + cap6_h):
        for x in range(9, 15):
            for y in range(9, 15):
                if 10 <= x <= 13 and 10 <= y <= 13:
                    continue
                blocks.append({"x": x, "y": y, "z": z, "type": mat})

    return dedup_blocks(blocks)

best = (-1, None, "")
for ram_r, ram_st in [(7.5, 5.5), (8.5, 5.5), (9.5, 5.5), (8.5, 6.5), (9.5, 6.5), (10.5, 6.5)]:
    for core_h, cap4_h, cap6_h in [(3, 2, 0), (4, 3, 1), (5, 3, 1), (5, 4, 2)]:
        for z1_m in ["stone", "iron", "wood"]:
            if z1_m == "iron" and cap6_h > 1: continue
            blks = make_compact(ram_r, ram_st, "cross_bridge", core_h, cap4_h, cap6_h, w8_h=2, z1_mode=z1_m, mat="stone")
            rc, msg, cost = validate(blks)
            if rc == 0:
                sc = evaluate(blks, 1000)
                if sc > best[0]:
                    best = (sc, blks, f"ram=({ram_r},{ram_st}) h=({core_h},{cap4_h},{cap6_h}) z1={z1_m} cost={cost} res={1000-cost}")
                    print(f"NEW BEST {sc:6.3f} | {best[2]}")
