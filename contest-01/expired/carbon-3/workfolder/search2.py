import ctypes
from explore import lib, to_c_blocks, save_fort, COST, TYPE_MAP, BlockSpec
lib.diagnose_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int, ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_double)]
lib.diagnose_fort.restype = None

NS = 500
sieges = lib.generate_sieges(NS, 777777)

def diag(blocks):
    arr = to_c_blocks(blocks)
    st = (ctypes.c_double * 6)()
    lib.diagnose_fort(arr, len(blocks), sieges, NS, st)
    cost = sum(COST[TYPE_MAP[b["type"]] if isinstance(b["type"], str) else b["type"]] for b in blocks)
    return cost, st[0], st[1], st[2], st[3], st[4], st[5]

def order_blocks(cell_map):
    # Priority repair order:
    # Crucial insight: z must be ordered 0 -> 1 -> 2 -> ... within each column,
    # AND inner columns (small d, small dx+dy) BEFORE outer columns!
    items = []
    for (x, y, z), mat in cell_map.items():
        dx = max(0, 11 - x, x - 12)
        dy = max(0, 11 - y, y - 12)
        d = max(dx, dy)
        # Put z=0 critical anti-ram inner cells and core-adjacent cells first!
        items.append((d, dx + dy, z, x, y, mat))
    items.sort()
    return [{"x": x, "y": y, "z": z, "type": mat} for (_, _, z, x, y, mat) in items]

def build_custom(
    roof_heights=(2, 3, 4), roof_mat="stone", roof_z2_mat=None,
    d1_face_z=3, d1_corner_z=3, d1_mat="stone", d1_z0_face_mat=None, d1_z0_corner_mat=None,
    d2_face_z=2, d2_mid_z=2, d2_corner_z=1, d2_mat="stone",
    d3_face_z=-1, d3_mid_z=-1, d3_corner_z=-1, d3_mat="stone",
    z0_apron_d=4, z0_cardinal_mat="stone", z0_diag_mat="wood", z0_cardinal_width=1,
    wood_interior=False
):
    cm = {}
    for x in range(24):
        for y in range(24):
            dx = max(0, 11 - x, x - 12)
            dy = max(0, 11 - y, y - 12)
            d = max(dx, dy)
            mn = min(dx, dy)
            if d == 0:
                for z in roof_heights:
                    cm[(x, y, z)] = (roof_z2_mat if (z == 2 and roof_z2_mat) else roof_mat)
            elif d == 1:
                zt = d1_face_z if mn == 0 else d1_corner_z
                for z in range(0, zt + 1):
                    m = d1_mat
                    if wood_interior and z < zt and d2_face_z >= z:
                        m = "wood"
                    if z == 0:
                        if mn == 0 and d1_z0_face_mat: m = d1_z0_face_mat
                        if mn == 1 and d1_z0_corner_mat: m = d1_z0_corner_mat
                    cm[(x, y, z)] = m
            elif d == 2:
                if mn == 0: zt = d2_face_z
                elif mn == 1: zt = d2_mid_z
                else: zt = d2_corner_z
                for z in range(0, zt + 1):
                    cm[(x, y, z)] = d2_mat
            elif d == 3:
                if mn == 0: zt = d3_face_z
                elif mn <= 2: zt = d3_mid_z
                else: zt = d3_corner_z
                for z in range(0, zt + 1):
                    cm[(x, y, z)] = d3_mat

            # Ground z=0 anti-ram apron out to z0_apron_d
            if 1 <= d <= z0_apron_d and (x, y, 0) not in cm:
                if mn <= z0_cardinal_width:
                    if z0_cardinal_mat:
                        cm[(x, y, 0)] = z0_cardinal_mat
                else:
                    if z0_diag_mat == "wood_cb":
                        if (x + y) % 2 == 0:
                            cm[(x, y, 0)] = "wood"
                    elif z0_diag_mat:
                        cm[(x, y, 0)] = z0_diag_mat
    return order_blocks(cm)

tests = [
    ("compact d2 + z0 apron d=4 (stone card, wood_cb diag)", dict(
        roof_heights=(2,3,4), d1_face_z=3, d1_corner_z=3,
        d2_face_z=2, d2_mid_z=2, d2_corner_z=0,
        z0_apron_d=4, z0_cardinal_mat="stone", z0_diag_mat="wood_cb", z0_cardinal_width=1)),
    ("compact d2 + z0 apron d=5 (stone card, stone diag)", dict(
        roof_heights=(2,3,4), d1_face_z=3, d1_corner_z=3,
        d2_face_z=2, d2_mid_z=2, d2_corner_z=1,
        z0_apron_d=5, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
    ("compact d2 + iron d1_z0 + z0 apron d=4 stone_card/wood_cb", dict(
        roof_heights=(2,3,4), d1_face_z=3, d1_corner_z=3,
        d1_z0_face_mat="iron", d1_z0_corner_mat="stone",
        d2_face_z=2, d2_mid_z=2, d2_corner_z=1,
        z0_apron_d=4, z0_cardinal_mat="stone", z0_diag_mat="wood_cb", z0_cardinal_width=1)),
    ("compact d2 taller (z=3) + iron d1_z0 + apron d=4 stone", dict(
        roof_heights=(2,3,4), d1_face_z=4, d1_corner_z=3,
        d1_z0_face_mat="iron", d1_z0_corner_mat="iron",
        d2_face_z=3, d2_mid_z=3, d2_corner_z=2,
        z0_apron_d=4, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
    ("slim d1+d2face + iron d1_z0 + apron d=5 stone_card/stone_diag", dict(
        roof_heights=(2,3), d1_face_z=3, d1_corner_z=2,
        d1_z0_face_mat="iron", d1_z0_corner_mat="stone",
        d2_face_z=2, d2_mid_z=1, d2_corner_z=0,
        z0_apron_d=5, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
    ("slim d1 only (iron z0, stone z1..3, roof 2..3) + apron d=5 stone", dict(
        roof_heights=(2,3), d1_face_z=3, d1_corner_z=2,
        d1_z0_face_mat="iron", d1_z0_corner_mat="iron",
        d2_face_z=-1, d2_mid_z=-1, d2_corner_z=-1,
        z0_apron_d=5, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
    ("slim d1 iron ALL + apron d=4 stone", dict(
        roof_heights=(2,3), roof_mat="iron", d1_face_z=2, d1_corner_z=2, d1_mat="iron",
        d2_face_z=-1, d2_mid_z=-1, d2_corner_z=-1,
        z0_apron_d=4, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
    ("wood interior + stone shell d2 + apron d=5 stone", dict(
        roof_heights=(2,3,4), roof_z2_mat="wood", d1_face_z=3, d1_corner_z=3,
        d2_face_z=3, d2_mid_z=3, d2_corner_z=2,
        z0_apron_d=5, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1,
        wood_interior=True)),
    ("d3 stepped pyramid stone (low cost?)", dict(
        roof_heights=(2,3,4), d1_face_z=3, d1_corner_z=3,
        d2_face_z=2, d2_mid_z=2, d2_corner_z=2,
        d3_face_z=1, d3_mid_z=1, d3_corner_z=0,
        z0_apron_d=5, z0_cardinal_mat="stone", z0_diag_mat="stone", z0_cardinal_width=1)),
]

print(f"{'Waves':>6} | {'Cost':>4} | {'KillB':>5} | {'KillR':>5} | {'CoinsLeft':>9} | {'HP_left':>7} | {'Col':>4} | Name")
for name, kw in tests:
    b = build_custom(**kw)
    cost, w, kb, kr, cl, hl, col = diag(b)
    print(f"{w:6.2f} | {cost:4d} | {kb*100:4.0f}% | {kr*100:4.0f}% | {cl:9.1f} | {hl:7.0f} | {col:4.1f} | {name}")
