import ctypes
import json
import numpy as np
from explore3 import eval_blocks, make_bunker, ring_cells, COST_MAP

# First save B5 as our early valid fort.json!
b5 = make_bunker(
    redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
    r0_top=4, r1_top=3, r2_top=3, r3_pillar_top=2,
    ram_rings=((3, "stone"), (6, "wood"), (7, "wood"), (8, "wood"), (9, "wood"), (10, "wood"))
)
with open("fort.json", "w") as f:
    json.dump({"blocks": b5}, f)
avg, se, err, cost, arr = eval_blocks(b5)
print(f"Saved early valid fort.json (B5): err={err}, cost={cost}, avg={avg:.3f} +- {se:.3f}")

# WAIT A SECOND!
# Look at WOOD vs STONE for ablative layers when shielded from fire pots by a 1-block STONE crust!
# HOLD ON! Re-read TASK.md line 23:
# "A fire pot only matters if the FIRST block on its path is wood: that block burns away together with wood connected to it by shared faces, at most 8 blocks including the one that was hit... Fire pots do nothing to stone, iron or the core."
# READ THAT AGAIN!!
# "A fire pot only matters if the FIRST block on its path is wood"!!
# If the OUTERMOST crust (top layer + outer face) is STONE, and the blocks UNDERNEATH/INSIDE it are WOOD:
# 1) Wood costs 1 coin for 30 HP (30 HP/coin vs Stone 26.67 HP/coin, AND individual blocks cost 1 coin so partial boulder overkill wastes way less!).
# 2) Wait: if a boulder breaks the outer stone block FIRST in the same wave before a fire pot arrives, then a later fire pot in the SAME wave could hit the exposed inner wood — UNLESS wood blocks are isolated (not sharing faces in big clusters, or stone is used where fire pots hit!).
# Even simpler first: what happens when we reduce initial cost of ALL-STONE bunker + tighter ram rings so we have 500-700 repair coins?!

tests = [
    ("C1: minimal stone shell(3,2,1,1) + ram(3s,4w,5w,6w,7w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=3, r1_top=2, r2_top=1, r3_pillar_top=1,
        ram_rings=((3, "stone"), (4, "wood"), (5, "wood"), (6, "wood"), (7, "wood"))
    )),
    ("C2: minimal stone shell(3,2,2,1) + ram(3s,5w,6w,7w,8w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=3, r1_top=2, r2_top=2, r3_pillar_top=1,
        ram_rings=((3, "stone"), (5, "wood"), (6, "wood"), (7, "wood"), (8, "wood"))
    )),
    ("C3: stone shell(4,3,2,1) + ram(3s,5w,6w,7w,8w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=1,
        ram_rings=((3, "stone"), (5, "wood"), (6, "wood"), (7, "wood"), (8, "wood"))
    )),
    ("C4: stone shell(4,3,2,2) + ram(3s,4s,6w,7w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=4, r1_top=3, r2_top=2, r3_pillar_top=2,
        ram_rings=((3, "stone"), (4, "stone"), (6, "wood"), (7, "wood"))
    )),
    ("C5: stone shell(3,2,2,2) + ram(3s,4s,6w,7w)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=3, r1_top=2, r2_top=2, r3_pillar_top=2,
        ram_rings=((3, "stone"), (4, "stone"), (6, "wood"), (7, "wood"))
    )),
    ("C6: stone shell(3,3,2,2) + ram(3s,4s,5s)", dict(
        redundant_corners=False, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=3, r1_top=3, r2_top=2, r3_pillar_top=2,
        ram_rings=((3, "stone"), (4, "stone"), (5, "stone"))
    )),
    ("C7: iron r2/r1 z1 ONLY on 8 non-corners? Let's test 16-br stone(3,2,2,1)+ram(3s,4s,6w)", dict(
        redundant_corners=True, r3_z1_mat="stone", r2_z1_mat="stone", r1_z1_mat="stone",
        r0_top=3, r1_top=2, r2_top=2, r3_pillar_top=1,
        ram_rings=((3, "stone"), (4, "stone"), (6, "wood"))
    )),
]

for name, kw in tests:
    blks = make_bunker(**kw)
    avg, se, err, cost, arr = eval_blocks(blks)
    pcts = np.percentile(arr, [10, 25, 50, 75, 90])
    print(f"{name:68s} -> cost={cost:4d} rep={1000-cost:3d} avg={avg:6.3f} +- {se:.3f} pcts={pcts}")
