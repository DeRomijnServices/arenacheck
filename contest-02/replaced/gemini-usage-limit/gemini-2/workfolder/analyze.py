import sim
from collections import Counter

sieges = [sim.generate_siege(3000 + i) for i in range(50)]
core_set = {(x, y, z) for x in (11, 12) for y in (11, 12) for z in (0, 1)}

total_boulders = 0
core_boulders = 0
last_cell_before_core = Counter()
cells_in_10_13 = Counter()
min_z_in_10_13 = Counter()
unblocked_by_canopy = 0

# Suppose we have a canopy at z >= 2 over x in 9..14, y in 9..14 (supported from core top 11..12! Wait: max 2 steps from 11..12!)
# Which (x,y) are within <= 2 Manhattan steps of {11, 12} x {11, 12}?
canopy_xy = set()
for x in range(24):
    for y in range(24):
        dx = 0 if 11 <= x <= 12 else min(abs(x - 11), abs(x - 12))
        dy = 0 if 11 <= y <= 12 else min(abs(y - 11), abs(y - 12))
        if dx + dy <= 2:
            canopy_xy.add((x, y))
print("Canopy xy from core top (<=2 steps):", len(canopy_xy), sorted(canopy_xy))

miss_canopy_z2 = 0
miss_canopy_last = Counter()

for s in sieges:
    for shots in s:
        for kind, dmg, cells in shots:
            if kind != "boulder":
                continue
            total_boulders += 1
            for idx, c in enumerate(cells):
                if c in core_set:
                    core_boulders += 1
                    if idx > 0:
                        last_cell_before_core[cells[idx - 1]] += 1
                    before = cells[:idx]
                    if not any((bx, by) in canopy_xy and bz >= 2 for (bx, by, bz) in before):
                        miss_canopy_z2 += 1
                        # print where it WAS at x in 8..15
                        for bc in before:
                            if 8 <= bc[0] <= 15 and 8 <= bc[1] <= 15:
                                miss_canopy_last[bc] += 1
                    break

print(f"Total boulders: {total_boulders}, hitting core: {core_boulders} ({100*core_boulders/total_boulders:.1f}%)")
print(f"Core-hitting boulders that NEVER touch canopy_xy at z>=2: {miss_canopy_z2} ({100*miss_canopy_z2/core_boulders:.1f}%)")
print("Top 15 last cells before core:")
for c, cnt in last_cell_before_core.most_common(15):
    print(f"  {c}: {cnt}")
print("Top 15 cells hit by boulders that duck under z>=2 canopy:")
for c, cnt in miss_canopy_last.most_common(15):
    print(f"  {c}: {cnt}")
