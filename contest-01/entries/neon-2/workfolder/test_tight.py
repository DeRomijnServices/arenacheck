import math
from sim import eval_blocks, save_fort

def make_sym_fort(class_map, priority_fn=None):
    """
    class_map: dict mapping (dx, dy, z) with 0 <= dx <= dy to block type ('wood', 'stone', 'iron')
    """
    grid = {}
    for x in range(24):
        for y in range(24):
            d1 = max(0, 11 - x, x - 12)
            d2 = max(0, 11 - y, y - 12)
            dx, dy = (d1, d2) if d1 <= d2 else (d2, d1)
            for z in range(10):
                if dx == 0 and dy == 0 and z <= 1:
                    continue
                t = class_map.get((dx, dy, z))
                if t:
                    grid[(x, y, z)] = t

    if priority_fn is None:
        def priority_fn(x, y, z, t):
            d1 = max(0, 11 - x, x - 12)
            d2 = max(0, 11 - y, y - 12)
            dist = math.hypot(d1, d2)
            return (round(dist, 2), z, x, y)

    blocks = [{"x": x, "y": y, "z": z, "type": t}
              for (x, y, z), t in sorted(grid.items(), key=lambda kv: priority_fn(kv[0][0], kv[0][1], kv[0][2], kv[1]))]
    return blocks

# Test several tight-shell designs!
def add_z0_circle(cm, r_max, types_by_r):
    for dx in range(12):
        for dy in range(dx, 12):
            if dx == 0 and dy == 0: continue
            dist = math.hypot(dx, dy)
            if dist <= r_max + 1e-9:
                idx = min(len(types_by_r) - 1, max(0, int(math.ceil(dist)) - 1))
                cm[(dx, dy, 0)] = types_by_r[idx]

designs = []

# 1. Pure Iron core seal (20 cells) + stone z=0 anti-ram
cm = {}
add_z0_circle(cm, 4.2, ["iron", "stone", "stone", "stone", "stone"])
cm[(0,1,1)] = "iron"
cm[(0,0,2)] = "iron"
cm[(0,1,2)] = "stone"
cm[(0,0,3)] = "stone"
designs.append(("Iron seal + 4r stone z0 + stone (012,003)", cm))

# 2. Iron seal + wood inside + stone cap
cm = {}
add_z0_circle(cm, 5.0, ["iron", "stone", "stone", "stone", "stone"])
cm[(0,1,1)] = "iron"
cm[(0,0,2)] = "iron"
cm[(0,1,2)] = "iron"
cm[(0,0,3)] = "iron"
designs.append(("Full Iron core+roof (011,002,012,003) + 5r z0", cm))

# 3. Ultra-compact Iron core seal ONLY (20 cells iron + 4 roof iron) + 2r iron z0
cm = {}
add_z0_circle(cm, 2.2, ["iron", "iron", "stone"])
cm[(0,1,1)] = "iron"
cm[(0,0,2)] = "iron"
cm[(0,1,2)] = "stone"
cm[(0,0,3)] = "iron"
designs.append(("Ultra-compact: 2r iron z0 + iron(011,002,003) + stone(012)", cm))

# 4. Ultra-compact: 1r iron + 2r stone z0, iron(011,002), stone(012,003,013)
cm = {}
add_z0_circle(cm, 3.2, ["iron", "stone", "stone", "stone"])
cm[(0,1,1)] = "iron"
cm[(0,0,2)] = "iron"
cm[(0,1,2)] = "stone"
cm[(0,0,3)] = "stone"
cm[(0,1,3)] = "stone"
designs.append(("Compact: 1iron+2stone z0 + iron(011,002) + stone(012,003,013)", cm))

# 5. Pure stone tight shell (no iron at all -> cheaper repairs!)
cm = {}
add_z0_circle(cm, 5.2, ["stone"]*6)
cm[(0,1,1)] = "stone"
cm[(0,0,2)] = "stone"
cm[(0,1,2)] = "stone"
cm[(0,0,3)] = "stone"
cm[(0,1,3)] = "stone"
cm[(1,1,2)] = "stone"
cm[(1,1,3)] = "stone"
designs.append(("Pure stone tight shell + 5r stone z0", cm))

# 6. Stone outer + wood inner!
cm = {}
add_z0_circle(cm, 5.2, ["stone"]*6)
cm[(0,1,1)] = "stone"
cm[(0,0,2)] = "wood"
cm[(0,0,3)] = "stone"
cm[(0,1,2)] = "stone"
cm[(0,1,3)] = "stone"
designs.append(("Stone tight shell + wood (002) under stone (003)", cm))

# 7. Thick roof + iron inner seal + minimal z=0 (no corners!)
cm = {}
for r in range(1, 7):
    cm[(0, r, 0)] = "iron" if r == 1 else "stone"
cm[(1, 1, 0)] = "stone"
cm[(1, 2, 0)] = "stone"
cm[(1, 3, 0)] = "stone"
cm[(2, 2, 0)] = "stone"
cm[(0, 1, 1)] = "iron"
cm[(0, 0, 2)] = "iron"
cm[(0, 1, 2)] = "stone"
cm[(0, 0, 3)] = "stone"
cm[(0, 1, 3)] = "stone"
designs.append(("Minimal cross z0 + iron(010,011,002) + stone(012,003,013)", cm))

# 8. Super-lean: ONLY 20 iron cells + 1 extra ring stone z0!
cm = {}
cm[(0, 1, 0)] = "iron"
cm[(0, 2, 0)] = "iron"
cm[(1, 1, 0)] = "stone"
cm[(1, 2, 0)] = "stone"
cm[(0, 3, 0)] = "stone"
cm[(0, 1, 1)] = "iron"
cm[(0, 0, 2)] = "iron"
cm[(0, 1, 2)] = "iron"
cm[(0, 0, 3)] = "stone"
designs.append(("Super-lean iron core + 2x iron cardinal z0", cm))

for name, cm in designs:
    b = make_sym_fort(cm)
    res = eval_blocks(b, n_sieges=500)
    print(f"{res['mean']:6.2f} ±{res['se']:.2f} | cost={res['cost']:4d} | ramD={res['ram_death_frac']:.2f} | coins={res['avg_coins_left']:5.1f} | col={res['avg_collapsed']:.1f} | {name}")
