import ctypes
from explore import lib, to_c_blocks, COST, TYPE_MAP, BlockSpec

lib.diagnose_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_double)]
lib.diagnose_fort.restype = None

NS = 400
sieges = lib.generate_sieges(NS, 314159)

def diag(blocks):
    arr = to_c_blocks(blocks)
    st = (ctypes.c_double * 6)()
    lib.diagnose_fort(arr, len(blocks), sieges, NS, st)
    cost = sum(COST[TYPE_MAP[b["type"]] if isinstance(b["type"], str) else b["type"]] for b in blocks)
    return cost, st[0], st[1], st[2], st[3], st[4], st[5]

def order_blocks(cm, mode="inner_first"):
    items = []
    for (x, y, z), mat in cm.items():
        dx = max(0, 11 - x, x - 12)
        dy = max(0, 11 - y, y - 12)
        d = max(dx, dy)
        if mode == "inner_first":
            key = (d, dx + dy, z, x, y)
        elif mode == "z0_ram_first":
            # Repair inner d<=1 first, then z=0 ram stoppers, then d>=2 upper
            grp = 0 if d <= 1 else (1 if z == 0 else 2)
            key = (grp, d, dx + dy, z, x, y)
        items.append((key, x, y, z, mat))
    items.sort()
    return [{"x": x, "y": y, "z": z, "type": mat} for (_, x, y, z, mat) in items]

results = []

# Sweep compact citadel sizes & materials + lean z=0 ram stoppers!
for cit_style in ["d1_stone", "d1_iron_face", "d15_cross", "d2_compact", "d2_cb_wood_stone", "d2_wood_in_stone", "d2_overhang"]:
    for roof_top in [3, 4]:
        for ram_style in ["none", "cross_d4_stone", "cross_d5_stone", "cross_d6_stone", "ring_d3_stone", "ring_d4_wood_cb", "cross_d5_stone_plus_diag_wood_cb", "d5_d7_d9_wood_cb", "ring_d5_d6_stone_cross"]:
            cm = {}
            for x in range(24):
                for y in range(24):
                    dx = max(0, 11 - x, x - 12)
                    dy = max(0, 11 - y, y - 12)
                    d = max(dx, dy)
                    mn = min(dx, dy)

                    # Roof d == 0
                    if d == 0:
                        for z in range(2, roof_top + 1):
                            if cit_style == "d2_wood_in_stone" and z < roof_top:
                                cm[(x, y, z)] = "wood"
                            elif cit_style == "d2_cb_wood_stone" and z < roof_top and ((x + y + z) % 2 == 0):
                                cm[(x, y, z)] = "wood"
                            else:
                                cm[(x, y, z)] = "stone"

                    # Citadel d >= 1
                    if cit_style == "d1_stone":
                        if d == 1:
                            zmax = 3 if mn == 0 else 2
                            for z in range(0, zmax + 1):
                                cm[(x, y, z)] = "stone"
                    elif cit_style == "d1_iron_face":
                        if d == 1:
                            zmax = 3 if mn == 0 else 2
                            for z in range(0, zmax + 1):
                                cm[(x, y, z)] = "iron" if (mn == 0 and z <= 2) else "stone"
                    elif cit_style == "d15_cross":
                        # d=1 full + d=2 ONLY orthogonal faces (dx=0,dy=2 -> 8 columns, no corners!)
                        if d == 1:
                            for z in range(0, 4 if mn == 0 else 3):
                                cm[(x, y, z)] = "stone"
                        elif d == 2 and mn == 0:
                            for z in range(0, 3):
                                cm[(x, y, z)] = "stone"
                    elif cit_style == "d2_compact":
                        if d == 1:
                            for z in range(0, 4):
                                cm[(x, y, z)] = "stone"
                        elif d == 2 and mn <= 1:
                            for z in range(0, 3):
                                cm[(x, y, z)] = "stone"
                    elif cit_style == "d2_cb_wood_stone":
                        if d == 1:
                            for z in range(0, 4):
                                cm[(x, y, z)] = "wood" if (z < 3 and (x + y + z) % 2 == 0) else "stone"
                        elif d == 2 and mn <= 1:
                            for z in range(0, 3):
                                cm[(x, y, z)] = "stone"
                    elif cit_style == "d2_wood_in_stone":
                        # d=1 is wood (checkerboarded with stone so max cluster=1? No, test pure wood vs cb!)
                        if d == 1:
                            for z in range(0, 4):
                                cm[(x, y, z)] = "wood" if (z < 3) else "stone"
                        elif d == 2:
                            zmax = 3 if mn <= 1 else 2
                            for z in range(0, zmax):
                                cm[(x, y, z)] = "stone"
                    elif cit_style == "d2_overhang":
                        # d=1 grounded (repaired!), d=2 ONLY at z=2..3 (overhang! NO z=0..1 miss catchers, never repaired!)
                        if d == 1:
                            for z in range(0, 4):
                                cm[(x, y, z)] = "stone"
                        elif d == 2 and mn <= 1:
                            for z in range(2, 4):
                                cm[(x, y, z)] = "stone"

                    # Ram defenses at z = 0
                    if ram_style == "cross_d4_stone":
                        if 1 <= d <= 4 and mn <= 1 and (x, y, 0) not in cm:
                            cm[(x, y, 0)] = "stone"
                    elif ram_style == "cross_d5_stone":
                        if 1 <= d <= 5 and mn <= 1 and (x, y, 0) not in cm:
                            cm[(x, y, 0)] = "stone"
                    elif ram_style == "cross_d6_stone":
                        if 1 <= d <= 6 and mn <= 1 and (x, y, 0) not in cm:
                            cm[(x, y, 0)] = "stone"
                    elif ram_style == "ring_d3_stone":
                        if 1 <= d <= 3 and (x, y, 0) not in cm:
                            cm[(x, y, 0)] = "stone"
                    elif ram_style == "ring_d4_wood_cb":
                        if 1 <= d <= 5 and (x, y, 0) not in cm:
                            if mn <= 1:
                                cm[(x, y, 0)] = "stone"
                            elif (x + y) % 2 == 0:
                                cm[(x, y, 0)] = "wood"
                    elif ram_style == "cross_d5_stone_plus_diag_wood_cb":
                        if 1 <= d <= 6 and (x, y, 0) not in cm:
                            if d <= 5 and mn <= 1:
                                cm[(x, y, 0)] = "stone"
                            elif 3 <= d <= 6 and (x + y) % 2 == 0:
                                cm[(x, y, 0)] = "wood"
                    elif ram_style == "d5_d7_d9_wood_cb":
                        if d in (5, 6, 7, 8, 9) and (x, y, 0) not in cm:
                            if mn <= 1 and d <= 6:
                                cm[(x, y, 0)] = "stone"
                            elif (x + y) % 2 == 0:
                                cm[(x, y, 0)] = "wood"
                    elif ram_style == "ring_d5_d6_stone_cross":
                        if 1 <= d <= 7 and (x, y, 0) not in cm:
                            if mn == 0 and d <= 7:
                                cm[(x, y, 0)] = "stone"
                            elif mn == 1 and d <= 5:
                                cm[(x, y, 0)] = "stone"
                            elif d in (4, 5, 6) and (x + y) % 2 == 0:
                                cm[(x, y, 0)] = "wood"

            blocks = order_blocks(cm, "z0_ram_first")
            cost, w, kb, kr, cl, hl, col = diag(blocks)
            if w > 0:
                results.append((w, cost, kb, kr, cl, hl, col, f"{cit_style} | roof={roof_top} | {ram_style}"))

results.sort(reverse=True)
print(f"{'Waves':>6} | {'Cost':>4} | {'KillB':>5} | {'KillR':>5} | {'CoinsLeft':>9} | {'HP_left':>7} | {'Col':>4} | Config")
for row in results[:25]:
    w, cost, kb, kr, cl, hl, col, name = row
    print(f"{w:6.2f} | {cost:4d} | {kb*100:4.0f}% | {kr*100:4.0f}% | {cl:9.1f} | {hl:7.0f} | {col:4.1f} | {name}")
