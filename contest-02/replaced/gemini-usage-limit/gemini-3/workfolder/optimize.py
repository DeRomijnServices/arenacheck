import json
import time
from build_and_sim import generate_siege, validate_fort, simulate_siege, is_core, COSTS


def save_fort(blocks_tuples, path="fort.json"):
    data = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for (x, y, z, t) in blocks_tuples]}
    ok, msg = validate_fort(data)
    if not ok:
        raise ValueError(f"INVALID FORT: {msg}")
    with open(path, "w") as f:
        json.dump(data, f, separators=(",", ":"))
    return msg


def ring_cells(r):
    # Chebyshev ring around core center (11.5, 11.5): r=1 is core (11..12), r=2 is 10..13, r=3 is 9..14, r=4 is 8..15
    lo = 12 - r
    hi = 11 + r
    res = []
    for x in range(lo, hi + 1):
        for y in range(lo, hi + 1):
            if x == lo or x == hi or y == lo or y == hi:
                if 0 <= x <= 23 and 0 <= y <= 23:
                    res.append((x, y))
    return res


def make_design(
    core_tower_types,          # list of types for z=2, 3, ... on {11,12}x{11,12}
    r4_wall_types,             # list of types for z=0, 1, 2, ... on ring r=4 (8..15 perimeter)
    r4_corners=True,           # include corners of r=4 wall above z=0?
    ram_rings=(),              # list of (r, type_mode) at z=0, e.g. (5, "stone") or (5, "wood_sep")
    core_skirt_z2=None,        # type for r=2 (10..13 perimeter) at z=2..
    core_skirt_z3=None,
    bridge_z1_type=None,       # bridge from r=4 z=1 inward to r=3, r=2 at z=1 (4 cardinal bands y/x in 10..13 or 11..12)
    bridge_width=2,            # 2 -> 11..12, 4 -> 10..13
    order_mode="repair_prio",
):
    blocks = []  # (prio, z, x, y, t) -> sorted by (z_dep, prio)

    def ram_type(x, y, mode):
        if mode == "stone":
            return "stone"
        if mode == "iron":
            return "iron"
        if mode == "wood":
            return "wood"
        if mode == "wood_stone_break":
            # Break wood components every 3rd cell with stone so max wood burn is 2!
            return "stone" if (x + 2 * y) % 3 == 0 else "wood"
        if mode == "wood_stone_break4":
            return "stone" if (x + y) % 4 == 0 else "wood"
        return mode

    used = {}

    # 1. Core tower {11,12}x{11,12} at z = 2..
    for dz, t in enumerate(core_tower_types):
        z = 2 + dz
        for x in (11, 12):
            for y in (11, 12):
                used[(x, y, z)] = (0 + dz, t)

    # 2. Core skirt at z=2, z=3 (r=2: 10..13 perimeter, 1 step from core top)
    if core_skirt_z2:
        for (x, y) in ring_cells(2):
            # skip extreme corners? (10,10) is 2 steps from (11,11) -> (10,11) is 1 step, (10,10) is 2 steps! Valid!
            used[(x, y, 2)] = (50, core_skirt_z2)
    if core_skirt_z3:
        for (x, y) in ring_cells(2):
            used[(x, y, 3)] = (51, core_skirt_z3)

    # 3. r=4 wall (x/y in 8..15 perimeter)
    r4 = ring_cells(4)
    for dz, t in enumerate(r4_wall_types):
        z = dz
        for (x, y) in r4:
            if not r4_corners and z > 0:
                if (x in (8, 15)) and (y in (8, 15)):
                    continue
            # Cardinal middle cells (9..14) get higher repair priority than corners!
            in_mid = (10 <= x <= 13) or (10 <= y <= 13)
            prio = (10 + dz) if in_mid else (20 + dz)
            used[(x, y, z)] = (prio, t)

    # 4. Bridge inward at z=1 from r=4 (x=8/15 or y=8/15) to r=3 (9/14) and r=2 (10/13)
    if bridge_z1_type:
        lo_c, hi_c = (11, 12) if bridge_width == 2 else (10, 13)
        for c in range(lo_c, hi_c + 1):
            for x in (9, 10, 13, 14):
                used[(x, c, 1)] = (60, bridge_z1_type)
            for y in (9, 10, 13, 14):
                used[(c, y, 1)] = (60, bridge_z1_type)

    # 5. Ram rings at z=0 (r >= 4)
    for idx, (r, mode) in enumerate(ram_rings):
        for (x, y) in ring_cells(r):
            if (x, y, 0) not in used:
                in_mid = (10 <= x <= 13) or (10 <= y <= 13)
                prio = (30 + idx) if in_mid else (40 + idx)
                used[(x, y, 0)] = (prio, ram_type(x, y, mode))

    # Order: strictly increasing z within any column! Putting all z=0, then z=1, then z=2.. guarantees bottom-up repair!
    # Wait: within repairable blocks, should core tower (z=2..3) be repaired BEFORE outer ram rings (z=0)?
    # YES! Because core tower z=2 sits directly on CORE (doesn't depend on z=0 or z=1!), so z=2 core tower can come FIRST in the list!
    items = []
    for (x, y, z), (prio, t) in used.items():
        # Sort by priority group, keeping z increasing within each (x, y) column!
        # If prio is column-consistent or monotonic in z, sorting by (prio, z, x, y) preserves bottom-up per column!
        items.append((prio, z, x, y, t))
    items.sort()
    # Double check bottom-up per column:
    seen_z = {}
    final = []
    # Actually sort each column bottom-up, and interleave columns/layers by prio:
    # Since prio increases with dz for core_tower (0+dz) and r4_wall (10+dz or 20+dz), (prio, z) is strictly increasing with z in every column!
    for prio, z, x, y, t in items:
        final.append((x, y, z, t))
    return final


if __name__ == "__main__":
    t0 = time.time()
    sieges = [generate_siege(3000 + i) for i in range(60)]
    print(f"Ready in {time.time()-t0:.2f}s")

    candidates = [
        ("A1: Tower(4st) + r4(z0..5 st) + ram(5,6 st)",
         make_design(["stone"]*4, ["stone"]*6, ram_rings=[(5, "stone"), (6, "stone")])),
        ("A2: Tower(3st) + r4(z0..4 st) + ram(5,6 st)",
         make_design(["stone"]*3, ["stone"]*5, ram_rings=[(5, "stone"), (6, "stone")])),
        ("A3: Tower(4st) + r4(z0..3 st) + ram(5,6,7 st)",
         make_design(["stone"]*4, ["stone"]*4, ram_rings=[(5, "stone"), (6, "stone"), (7, "stone")])),
        ("A4: Tower(5st) + r4(z0..2 st) + ram(5,6,7 st)",
         make_design(["stone"]*5, ["stone"]*3, ram_rings=[(5, "stone"), (6, "stone"), (7, "stone")])),
        ("B1: Tower(5st) + skirt2 + r4(z0..2 st) + bridge1 + ram(5,6 st)",
         make_design(["stone"]*5, ["stone"]*3, core_skirt_z2="stone", bridge_z1_type="stone", bridge_width=4, ram_rings=[(5, "stone"), (6, "stone")])),
        ("B2: Tower(4st) + skirt2,3 + r4(z0..1 st) + bridge1 + ram(5,6,7 st)",
         make_design(["stone"]*4, ["stone"]*2, core_skirt_z2="stone", core_skirt_z3="stone", bridge_z1_type="stone", bridge_width=4, ram_rings=[(5, "stone"), (6, "stone"), (7, "stone")])),
        ("C1: WoodBreak! Tower(4st) + r4(z0..4 wsb) + ram(5..9 wsb)",
         make_design(["stone"]*4, ["stone"]*5, ram_rings=[(5, "wood_stone_break"), (6, "wood_stone_break"), (7, "wood_stone_break"), (8, "wood_stone_break")])),
        ("C2: Minimal init + HUGE repair! Tower(3st) + r4(z0..3 st) + ram(5 st)",
         make_design(["stone"]*3, ["stone"]*4, ram_rings=[(5, "stone")])),
        ("C3: Minimal init2! Tower(4st) + r4(z0..2 st) + bridge1(st) + ram(5 st)",
         make_design(["stone"]*4, ["stone"]*3, bridge_z1_type="stone", bridge_width=4, ram_rings=[(5, "stone")])),
        ("C4: Ultra tight! Tower(6st) + skirt2,3(st) + r4(z0..1 st) + bridge1(ir) + ram(5,6 wsb)",
         make_design(["stone"]*6, ["stone"]*2, core_skirt_z2="stone", core_skirt_z3="stone", bridge_z1_type="iron", bridge_width=2, ram_rings=[(5, "wood_stone_break"), (6, "wood_stone_break")])),
    ]

    best_score = -1.0
    best_blocks = None
    best_name = None
    for name, blks in candidates:
        data = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for (x, y, z, t) in blks]}
        ok, msg = validate_fort(data)
        if not ok:
            print(f"INVALID {name}: {msg}")
            continue
        sc = sum(simulate_siege(blks, s) for s in sieges) / len(sieges)
        cost = sum(COSTS[t] for _, _, _, t in blks)
        print(f"{sc:6.2f} | cost={cost:4d} rep={1000-cost:4d} n={len(blks):3d} | {name}")
        if sc > best_score:
            best_score = sc
            best_blocks = blks
            best_name = name

    msg = save_fort(best_blocks)
    print(f"Saved best ({best_name}, {best_score:.2f}): {msg}")
