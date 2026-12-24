import time
from sim_wrapper import lib, validate, evaluate, save_fort

t0 = time.time()
lib.init_bank(1000, 424242)
print(f"Bank 1000 ready in {time.time()-t0:.2f}s")

def sort_repair_order(blocks):
    # Crucial: z ascending first so bottom-to-top repair always succeeds in a single walk!
    # Within same z: prioritize cells closest to core, then higher strength blocks
    def key(b):
        dist = max(abs(b["x"] - 11.5), abs(b["y"] - 11.5))
        return (b["z"], dist, b["x"], b["y"])
    return sorted(blocks, key=key)

def dedup_blocks(blocks):
    seen = {}
    for b in blocks:
        k = (b["x"], b["y"], b["z"])
        if k == (11,11,0) or k == (11,12,0) or k == (12,11,0) or k == (12,12,0): continue
        if k == (11,11,1) or k == (11,12,1) or k == (12,11,1) or k == (12,12,1): continue
        if b["z"] == 0 and 9 <= b["x"] <= 14 and 9 <= b["y"] <= 14: continue
        if not (0 <= b["x"] < 24 and 0 <= b["y"] < 24 and 0 <= b["z"] < 10): continue
        seen[k] = b
    return sort_repair_order(list(seen.values()))

# Prototype 1: Pure repairable 8..15 ring wall (z=0..H_wall) + 11..12 core tower (z=2..H_core)
def make_ring_and_tower(h_wall, h_core, wall_type, core_type, ram_type=None):
    blocks = []
    if ram_type is None:
        ram_type = wall_type
    for x in range(8, 16):
        for y in range(8, 16):
            if x in (8, 15) or y in (8, 15):
                for z in range(h_wall):
                    t = ram_type if z == 0 else wall_type
                    blocks.append({"x": x, "y": y, "z": z, "type": t})
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, 2 + h_core):
                blocks.append({"x": x, "y": y, "z": z, "type": core_type})
    return dedup_blocks(blocks)

# Prototype 2: Core mushroom (4x4 dome on z>=2 hanging from core top + 8..15 z=0..H_wall ring)
def make_mushroom_and_ring(h_ring, h_cap_inner, h_cap_outer, ring_t, inner_t, outer_t, z1_bridge=False, bridge_t="iron"):
    blocks = []
    # 8..15 ring
    for x in range(8, 16):
        for y in range(8, 16):
            if x in (8, 15) or y in (8, 15):
                for z in range(h_ring):
                    blocks.append({"x": x, "y": y, "z": z, "type": ring_t})
    # Optional z=1 bridge from 8..15 inward to 10..13
    if z1_bridge:
        for x in range(9, 15):
            for y in range(9, 15):
                if (x in (11, 12) and y in (11, 12)):
                    continue
                blocks.append({"x": x, "y": y, "z": 1, "type": bridge_t})
    # 2x2 core column
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, 2 + h_cap_inner):
                blocks.append({"x": x, "y": y, "z": z, "type": inner_t})
    # 4x4 outer cap (x,y in 10..13 minus 11..12)
    for x in range(10, 14):
        for y in range(10, 14):
            if x in (11, 12) and y in (11, 12):
                continue
            for z in range(2, 2 + h_cap_outer):
                blocks.append({"x": x, "y": y, "z": z, "type": outer_t})
    return dedup_blocks(blocks)

tests = [
    ("Ring(stone h=3)+Tower(stone h=4)", make_ring_and_tower(3, 4, "stone", "stone")),
    ("Ring(stone h=4)+Tower(stone h=5)", make_ring_and_tower(4, 5, "stone", "stone")),
    ("Ring(stone h=5)+Tower(stone h=6)", make_ring_and_tower(5, 6, "stone", "stone")),
    ("Ring(wood/st)+Tower(iron h=4)", make_ring_and_tower(4, 4, "stone", "iron")),
    ("Mushroom(ring=2 st, in=4 st, out=3 st)", make_mushroom_and_ring(2, 4, 3, "stone", "stone", "stone")),
    ("Mushroom(ring=3 st, in=5 st, out=3 st)", make_mushroom_and_ring(3, 5, 3, "stone", "stone", "stone")),
    ("Mushroom+z1bridge(st)", make_mushroom_and_ring(2, 5, 3, "stone", "stone", "stone", True, "stone")),
    ("Mushroom+z1bridge(iron base)", make_mushroom_and_ring(2, 4, 3, "stone", "stone", "stone", True, "iron")),
]

for name, blks in tests:
    t1 = time.time()
    rc, msg, cost = validate(blks)
    if rc != 0:
        print(f"{name:42s} INVALID: {msg} (cost={cost})")
    else:
        sc = evaluate(blks, 1000)
        dt = (time.time() - t1) * 1000
        print(f"{name:42s} cost={cost:4d} reserve={1000-cost:4d} mean={sc:6.3f} ({dt:.1f}ms)")
