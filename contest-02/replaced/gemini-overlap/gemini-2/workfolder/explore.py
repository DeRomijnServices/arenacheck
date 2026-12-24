import math
import sim

pool = sim.SiegePool(300, seed=42)

def test_design(name, blocks):
    # Ensure bottom-to-top z ordering within each (x,y), and priority ordering across (x,y)!
    err, msg, cost = sim.validate(blocks)
    if err != 0:
        print(f"[INVALID] {name}: {msg} (cost={cost})")
        return -1
    avg, scores = pool.eval(blocks, return_scores=True)
    print(f"{avg:6.3f} (min={min(scores):2d}, max={max(scores):2d}) | cost={cost:4d} (rep={1000-cost:3d}) | n={len(blocks):3d} | {name}")
    return avg

def sort_blocks_priority(blocks_dict):
    # blocks_dict: (x,y,z) -> type
    # Repair rule requires (x, y, z-1) to be standing before (x, y, z) is repaired!
    # So primary sort by z? WAIT: if we sort by priority of (x,y) column, and within each (x,y) column sort by z=0,1,2,...,
    # then when repairing column (x,y), z=0 is repaired right before z=1, z=2, etc.!
    # That strictly dominates sorting globally by z because when coins run low, a high-priority column gets repaired all the way up
    # instead of spending all remaining coins on outer z=0 blocks!
    by_xy = {}
    for (x, y, z), t in blocks_dict.items():
        by_xy.setdefault((x, y), []).append((z, t))
    # Priority of column (x,y): closer to (11.5, 11.5) = higher priority!
    cols = sorted(by_xy.keys(), key=lambda xy: math.hypot(xy[0] - 11.5, xy[1] - 11.5))
    out = []
    for (x, y) in cols:
        for z, t in sorted(by_xy[(x, y)]):
            out.append((x, y, z, t))
    return out

# Idea 1: Thick grounded multi-ring citadel (Rings 4 & 5, i.e., 7..16 and 8..15) + Core top tower (11..12, z=2..5) + z=0 ram shield
for init_target in range(1):
    for r_iron0 in [0.0, 4.3]:
        for r_stone0 in [5.5, 6.5, 7.5]:
            for r_wood0 in [r_stone0, 8.5, 9.5]:
                for h4 in [5, 6, 7]:
                    for h5 in [0, 4, 5, 6]:
                        b = {}
                        # Core tower
                        for z in range(2, 6):
                            for x in (11, 12):
                                for y in (11, 12):
                                    b[(x, y, z)] = "stone"
                        # z=0 ram shield
                        for x in range(24):
                            for y in range(24):
                                if 9 <= x <= 14 and 9 <= y <= 14: continue
                                d = math.hypot(x - 11.5, y - 11.5)
                                if d <= r_iron0:
                                    b[(x, y, 0)] = "iron"
                                elif d <= r_stone0:
                                    b[(x, y, 0)] = "stone"
                                elif d <= r_wood0:
                                    # firebreak wood: no >4 connected
                                    if (x % 3 != 0) or (y % 3 != 0):
                                        b[(x, y, 0)] = "wood"
                        # Ring 4 wall (8..15 border)
                        for x in range(8, 16):
                            for y in range(8, 16):
                                if x in (8, 15) or y in (8, 15):
                                    if x in (8, 15) and y in (8, 15): continue # round corners
                                    for z in range(1, h4):
                                        b[(x, y, z)] = "stone"
                        # Ring 5 wall (7..16 border)
                        if h5 > 0:
                            for x in range(7, 17):
                                for y in range(7, 17):
                                    if x in (7, 16) or y in (7, 16):
                                        if abs(x - 11.5) + abs(y - 11.5) > 8.5: continue
                                        for z in range(1, h5):
                                            b[(x, y, z)] = "stone"
                        bl = sort_blocks_priority(b)
                        err, _, cost = sim.validate(bl)
                        if err == 0 and cost <= 850:
                            avg = pool.eval(bl)
                            if avg > 7.5:
                                test_design(f"MultiRing ri={r_iron0} rs={r_stone0} rw={r_wood0} h4={h4} h5={h5}", bl)

print("--- Testing Tight Core Citadel (z=1 bridge + 10..13 repairable upper shell) ---")
for z1_mat in ["stone", "iron"]:
    for shell_mat in ["stone", "wood_in_stone"]:
        for r_stone0 in [6.0, 7.0, 8.0]:
            for r_wood0 in [r_stone0, 9.0, 10.5]:
                for top_h in [5, 6]:
                    b = {}
                    # z=0 ram base
                    for x in range(24):
                        for y in range(24):
                            if 9 <= x <= 14 and 9 <= y <= 14: continue
                            d = math.hypot(x - 11.5, y - 11.5)
                            if d <= r_stone0:
                                b[(x, y, 0)] = "stone"
                            elif d <= r_wood0:
                                if ((x + y) % 2 == 0) or (x % 2 == 0 and y % 3 != 0):
                                    b[(x, y, 0)] = "wood"
                    # 4 cardinal buttresses at Ring 4 (x=8,15 with y=10..13 and y=8,15 with x=10..13) z=1..4
                    # supporting z=1 bridge at 9..14!
                    for x in range(8, 16):
                        for y in range(8, 16):
                            if 9 <= x <= 14 and 9 <= y <= 14: continue
                            if (10 <= x <= 13) or (10 <= y <= 13):
                                for z in range(1, 5):
                                    b[(x, y, z)] = "stone"
                    # z=1 bridge inside 9..14 (all cells in 9..14 x 9..14 with 10<=x<=13 or 10<=y<=13, plus corners 10,10!)
                    # Wait: (10,10,1) is 1 step from (10,9,1) which is 1 step from (10,8,1) [dist=0]! So (10,10,1) has dist=2!
                    for x in range(9, 15):
                        for y in range(9, 15):
                            if x in (11, 12) and y in (11, 12): continue
                            if (9 <= x <= 14 and 10 <= y <= 13) or (10 <= x <= 13 and 9 <= y <= 14):
                                is_inner = (10 <= x <= 13 and 10 <= y <= 13)
                                b[(x, y, 1)] = z1_mat if is_inner else "stone"
                    # Now on top of z=1 bridge AND core: tight 10..13 x 10..13 tower up to top_h, plus 9..14 skirt at z=2..4!
                    for z in range(2, top_h):
                        for x in range(9, 15):
                            for y in range(9, 15):
                                if 10 <= x <= 13 and 10 <= y <= 13:
                                    if shell_mat == "wood_in_stone" and x in (11,12) and y in (11,12) and z < top_h - 1:
                                        b[(x, y, z)] = "wood"
                                    else:
                                        b[(x, y, z)] = "stone"
                                elif z <= 4 and ((10 <= x <= 13) or (10 <= y <= 13)):
                                    b[(x, y, z)] = "stone"
                    bl = sort_blocks_priority(b)
                    err, msg, cost = sim.validate(bl)
                    if err == 0:
                        avg = pool.eval(bl)
                        if avg > 7.5:
                            test_design(f"TightCitadel z1={z1_mat} sh={shell_mat} rs={r_stone0} rw={r_wood0} th={top_h}", bl)
