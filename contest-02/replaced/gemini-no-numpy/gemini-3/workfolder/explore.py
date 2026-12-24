import json
from sim import generate_siege, simulate_siege, validate_fort, prep_blocks, is_core, COST, HP

sieges = [generate_siege(3000 + i) for i in range(100)]


def eval_fort(blocks_dict, label=""):
    # blocks_dict: {(x,y,z): type} or ordered list of dicts
    if isinstance(blocks_dict, dict):
        # Default bottom-up order, closer to core first!
        items = sorted(
            blocks_dict.items(),
            key=lambda kv: (kv[0][2], max(abs(kv[0][0] - 11.5), abs(kv[0][1] - 11.5)), abs(kv[0][0] - 11.5) + abs(kv[0][1] - 11.5))
        )
        fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in items]}
    else:
        fort = blocks_dict
    ok, msg = validate_fort(fort)
    if not ok:
        print(f"[{label}] INVALID: {msg}")
        return -1, fort
    pb = prep_blocks(fort)
    scores = [simulate_siege(pb, s) for s in sieges]
    avg = sum(scores) / len(scores)
    cost = sum(COST[b["type"]] for b in fort["blocks"])
    print(f"[{label}] avg={avg:.2f} (min={min(scores)}, max={max(scores)}) | blocks={len(fort['blocks'])}, cost={cost}, repair={1000-cost}")
    return avg, fort


# 1. Pure r=3.5 stone wall (z=0..4) + core roof (z=2..4) + outer ram ring
b1 = {}
for x in range(8, 16):
    for y in range(8, 16):
        if max(abs(x - 11.5), abs(y - 11.5)) == 3.5:
            for z in range(5):
                b1[(x, y, z)] = "stone"
for x in (11, 12):
    for y in (11, 12):
        for z in (2, 3, 4):
            b1[(x, y, z)] = "stone"
# Add ram ring at r=7.5, 8.5, 9.5
for x in range(24):
    for y in range(24):
        d = max(abs(x - 11.5), abs(y - 11.5))
        if d in (7.5, 8.5):
            b1[(x, y, 0)] = "wood"
eval_fort(b1, "P1_r3.5_stone_z0..4_plus_ram_wood")

# 1b. Spend less upfront (more repair money!) - wood/stone mix on r=3.5
b1b = {}
for x in range(8, 16):
    for y in range(8, 16):
        if max(abs(x - 11.5), abs(y - 11.5)) == 3.5:
            for z in range(4):
                b1b[(x, y, z)] = "stone"
for x in (11, 12):
    for y in (11, 12):
        for z in (2, 3, 4):
            b1b[(x, y, z)] = "stone"
for x in range(24):
    for y in range(24):
        d = max(abs(x - 11.5), abs(y - 11.5))
        if d in (6.5, 7.5, 8.5, 9.5):
            b1b[(x, y, 0)] = "wood" if (x + y) % 2 == 0 else "stone" if d == 8.5 else "wood"
# Wait keep cost <= 1000
b1b_clean = {}
for k, v in b1b.items():
    b1b_clean[k] = "wood" if k[2] == 0 and max(abs(k[0]-11.5), abs(k[1]-11.5)) > 4 else v
eval_fort(b1b_clean, "P1b_r3.5_z0..3_more_repair")

# 2. Tight core bridge + iron base at z=1 (10..13) + stone cap + deadzone ram defense
b2 = {}
# Core top z=2,3,4
for x in (11, 12):
    for y in (11, 12):
        for z in (2, 3, 4):
            b2[(x, y, z)] = "stone"
# Bridges from r=3.5 to r=1.5 at z=1
for side in range(4):
    for u in (11, 12):
        for r_step, x_off in enumerate((8, 9, 10)):
            if side == 0: cx, cy = x_off, u
            elif side == 1: cx, cy = 23 - x_off, u
            elif side == 2: cx, cy = u, x_off
            else: cx, cy = u, 23 - x_off
            if x_off == 8:
                b2[(cx, cy, 0)] = "iron"
                b2[(cx, cy, 1)] = "iron"
            else:
                b2[(cx, cy, 1)] = "iron"
            b2[(cx, cy, 2)] = "stone"
            b2[(cx, cy, 3)] = "stone"
# Corners (10,10), (10,13), (13,10), (13,13) at z=2,3 (supported from core top d=2!)
for cx in (10, 13):
    for cy in (10, 13):
        b2[(cx, cy, 2)] = "iron"
        b2[(cx, cy, 3)] = "stone"
# Ram defense at r=5.5..10.5
for x in range(24):
    for y in range(24):
        d = max(abs(x - 11.5), abs(y - 11.5))
        if d in (6.5, 7.5, 8.5, 9.5, 10.5):
            # Firebreak: stone every other or checkerboard? Let's test stone on cardinal corridors, wood elsewhere with gaps
            if min(abs(x - 11.5), abs(y - 11.5)) <= 2.5:
                b2[(x, y, 0)] = "stone"
            elif (x + y) % 2 == 0:
                b2[(x, y, 0)] = "wood"
eval_fort(b2, "P2_tight_iron_bridge_plus_ram")

# 3. Minimalist high-repair fort: ONLY core top + r=3.5 wall + deadzone ram defense with ~500 repair coins!
for z_max in (3, 4, 5):
    b3 = {}
    for x in range(8, 16):
        for y in range(8, 16):
            if max(abs(x - 11.5), abs(y - 11.5)) == 3.5:
                for z in range(z_max + 1):
                    b3[(x, y, z)] = "stone"
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, z_max + 1):
                b3[(x, y, z)] = "stone"
    # Checkerboard wood at r=7.5..10.5 (fireproof size-1 wood components!) + stone ring at r=8.5
    for x in range(24):
        for y in range(24):
            d = max(abs(x - 11.5), abs(y - 11.5))
            if d in (6.5, 7.5, 9.5, 10.5) and (x + y) % 2 == 0:
                b3[(x, y, 0)] = "wood"
            elif d == 8.5:
                b3[(x, y, 0)] = "stone"
    eval_fort(b3, f"P3_r3.5_stone_zmax{z_max}_high_repair")
