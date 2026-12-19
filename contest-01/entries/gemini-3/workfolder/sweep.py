from sim import Simulator, save_fort
from explore import sort_blocks_for_repair, default_prio

sim = Simulator(n_sieges=400, seed=20261219)

def eval_bd(bd, prio=default_prio, label=""):
    blocks = sort_blocks_for_repair(bd, prio)
    err, cost = sim.validate(blocks)
    if err != 0:
        print(f"INVALID {label}: err={err} cost={cost}")
        return -1, cost, blocks
    avg = sim.evaluate(blocks)
    if label:
        print(f"{label:42s} | cost={cost:4d} (rep={1000-cost:3d}) n={len(blocks):3d} -> {avg:.3f}")
    return avg, cost, blocks

def build_fort(
    roof_z=(2, 3, 4),        # materials on top of core (11..12, 11..12) for z=2,3,...
    r2_ortho=(2, 2, 2, 2),   # materials at 8 face-adj r=2 cells for z=0,1,2,...
    r2_diag=(2, 2, 2, 2),    # materials at 4 corner r=2 cells for z=0,1,2,...
    r3_ortho={},             # {z: mat} for r=3 non-corner
    r3_diag={},              # {z: mat} for r=3 corner
    r4_ring={},              # {z: mat} for r=4
    ram_rings=[],            # [(r, mode), ...] at z=0
):
    bd = {}
    # Core roof
    for x in (11, 12):
        for y in (11, 12):
            for idx_z, mat in enumerate(roof_z):
                if mat: bd[(x, y, 2 + idx_z)] = mat

    # r=2
    for x in range(10, 14):
        for y in range(10, 14):
            if x in (11, 12) and y in (11, 12): continue
            is_c = (x in (10, 13)) and (y in (10, 13))
            seq = r2_diag if is_c else r2_ortho
            for z, mat in enumerate(seq):
                if mat: bd[(x, y, z)] = mat

    # r=3
    for x in range(9, 15):
        for y in range(9, 15):
            if 10 <= x <= 13 and 10 <= y <= 13: continue
            is_c = (x in (9, 14)) and (y in (9, 14))
            mp = r3_diag if is_c else r3_ortho
            for z, mat in mp.items():
                if mat: bd[(x, y, z)] = mat

    # r=4
    for x in range(8, 16):
        for y in range(8, 16):
            if 9 <= x <= 14 and 9 <= y <= 14: continue
            for z, mat in r4_ring.items():
                if mat: bd[(x, y, z)] = mat

    # Outer z=0 ram rings
    for r, mode in ram_rings:
        lo, hi = 12 - r, 11 + r
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x != lo and x != hi and y != lo and y != hi:
                    continue
                if (x, y, 0) in bd: continue
                if mode == 1 or mode == "wood":
                    bd[(x, y, 0)] = 1
                elif mode == 2 or mode == "stone":
                    bd[(x, y, 0)] = 2
                elif mode == 3 or mode == "iron":
                    bd[(x, y, 0)] = 3
                elif mode == "fb":
                    bd[(x, y, 0)] = 2 if ((x + 2 * y) % 5 == 0) else 1
                elif mode == "chk":
                    bd[(x, y, 0)] = 2 if ((x + y) % 2 == 0) else 1
    return bd

print("--- Testing Ram Ring Placement & Materials ---")
for rname, rrings in [
    ("r2..5 stone", [(3, 2), (4, 2), (5, 2)]),
    ("r2..6 stone", [(3, 2), (4, 2), (5, 2), (6, 2)]),
    ("moat r5..7 stone", [(5, 2), (6, 2), (7, 2)]),
    ("moat r5..8 fb", [(5, "fb"), (6, "fb"), (7, "fb"), (8, "fb")]),
    ("moat r5..9 fb", [(5, "fb"), (6, "fb"), (7, "fb"), (8, "fb"), (9, "fb")]),
    ("moat r5..8 stone/fb", [(5, 2), (6, 2), (7, "fb"), (8, "fb")]),
    ("moat r6..9 stone/fb", [(6, 2), (7, 2), (8, "fb"), (9, "fb")]),
    ("r3..6 stone + r7..8 fb", [(3, 2), (4, 2), (5, 2), (6, 2), (7, "fb"), (8, "fb")]),
    ("r2 iron z0 + moat r5..8 fb", [(5, "fb"), (6, "fb"), (7, "fb"), (8, "fb")]),
]:
    r2o = (3, 2, 2, 2, 2) if "r2 iron" in rname else (2, 2, 2, 2, 2)
    bd = build_fort(
        roof_z=(2, 2, 2),
        r2_ortho=r2o,
        r2_diag=(2, 2, 2, 2),
        ram_rings=rrings,
    )
    eval_bd(bd, label=rname)

print("\n--- Testing Bunker Thickness & Heights with Moat r5..8 ---")
base_ram = [(5, 2), (6, "fb"), (7, "fb"), (8, "fb")]
for bname, kw in [
    ("bunker r2 z0..4 + roof z2..4", dict(roof_z=(2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2))),
    ("bunker r2+r3 full stone z0..3", dict(roof_z=(2,2,2), r2_ortho=(2,2,2,2), r2_diag=(2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2}, r3_diag={0:2,1:2,2:2,3:2})),
    ("bunker r2+r3 full stone z0..4", dict(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2,4:2}, r3_diag={0:2,1:2,2:2,3:2})),
    ("bunker r2 iron(z0..2)+r3 stone", dict(roof_z=(3,2,2), r2_ortho=(3,3,2,2), r2_diag=(2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2}, r3_diag={0:2,1:2,2:2})),
    ("bunker r2+r3+r4 stone dome", dict(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2,4:2}, r3_diag={0:2,1:2,2:2,3:2}, r4_ring={0:2,1:2,2:2,3:2})),
    ("bunker r2 stone + r3 overhang z1..4", dict(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2,2), r3_ortho={1:2,2:2,3:2,4:2}, r3_diag={2:2,3:2,4:2})),
    ("bunker r2 stone + r3 z0..4 no corners", dict(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2,4:2}, r3_diag={})),
]:
    bd = build_fort(ram_rings=base_ram, **kw)
    eval_bd(bd, label=bname)
