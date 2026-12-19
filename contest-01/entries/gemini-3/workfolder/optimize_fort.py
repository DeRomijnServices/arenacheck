from sim import Simulator, save_fort
from explore import sort_blocks_for_repair
from diag_and_opt import diagnose

sim = Simulator(n_sieges=400, seed=20261219)

# Let's parameterize cell symmetry classes!
# Every cell (x, y, z) has:
#   dmin = min(|x - 11.5|, |y - 11.5|)  in {0.5, 1.5, 2.5, ..., 11.5}
#   dmax = max(|x - 11.5|, |y - 11.5|)  in {0.5, 1.5, 2.5, ..., 11.5}
#   z in 0..9
# Notice (0.5, 0.5, 0..1) is CORE.

def make_composite(
    core_z2=3,               # (0.5, 0.5, z=2) [4 cells]
    core_upper=(2, 2, 0),    # (0.5, 0.5, z=3,4,5)
    r2_ortho=(3, 3, 2, 2, 2),# (0.5, 1.5, z=0,1,2,3,4) [8 cols]
    r2_diag=(2, 2, 2, 2, 0), # (1.5, 1.5, z=0,1,2,3,4) [4 cols]
    r3_0=(2, 2, 2, 2, 0),    # (0.5, 2.5, z=0..4) [8 cols]
    r3_1=(2, 2, 2, 2, 0),    # (1.5, 2.5, z=0..4) [8 cols]
    r3_2=(0, 0, 0, 0, 0),    # (2.5, 2.5, z=0..4) [4 cols]
    z0_extra={},             # {(dmin, dmax): mat_code} at z=0
    prio_mode="inner_first",
):
    # mat_code: 0=empty, 1=wood, 2=stone, 3=iron,
    # 12 = 3D wood-stone checkerboard ((x+y+z)%2==0 -> wood else stone)
    # 21 = 3D wood-stone checkerboard ((x+y+z)%2==0 -> stone else wood)
    # 120 = firebreak wood ((x+2y)%5==0 -> stone else wood)
    def resolve(mat, x, y, z):
        if mat in (0, 1, 2, 3): return mat
        if mat == 12: return 1 if (x + y + z) % 2 == 0 else 2
        if mat == 21: return 2 if (x + y + z) % 2 == 0 else 1
        if mat == 120: return 2 if (x + 2 * y + z) % 5 == 0 else 1
        return 0

    bd = {}
    for x in range(24):
        for y in range(24):
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            if dmax == 0.5:
                if core_z2:
                    bd[(x, y, 2)] = resolve(core_z2, x, y, 2)
                for i, m in enumerate(core_upper):
                    if m: bd[(x, y, 3 + i)] = resolve(m, x, y, 3 + i)
            elif dmax == 1.5 and dmin == 0.5:
                for z, m in enumerate(r2_ortho):
                    if m: bd[(x, y, z)] = resolve(m, x, y, z)
            elif dmax == 1.5 and dmin == 1.5:
                for z, m in enumerate(r2_diag):
                    if m: bd[(x, y, z)] = resolve(m, x, y, z)
            elif dmax == 2.5 and dmin == 0.5:
                for z, m in enumerate(r3_0):
                    if m: bd[(x, y, z)] = resolve(m, x, y, z)
            elif dmax == 2.5 and dmin == 1.5:
                for z, m in enumerate(r3_1):
                    if m: bd[(x, y, z)] = resolve(m, x, y, z)
            elif dmax == 2.5 and dmin == 2.5:
                for z, m in enumerate(r3_2):
                    if m: bd[(x, y, z)] = resolve(m, x, y, z)

            if (dmin, dmax) in z0_extra and (x, y, 0) not in bd:
                m = resolve(z0_extra[(dmin, dmax)], x, y, 0)
                if m: bd[(x, y, 0)] = m

    if prio_mode == "inner_first":
        def prio(x, y, z, t):
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            return (dmax, dmin, z)
    elif prio_mode == "ablative_before_outer_ram":
        # Prioritize core neighborhood (dmax <= 2.5) first, inner to outer, then z=0 ram rings!
        def prio(x, y, z, t):
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            tier = 0 if (dmax <= 1.5 and z <= 2) else (1 if dmax <= 2.5 else 2)
            return (tier, dmax, dmin, z)

    return sort_blocks_for_repair(bd, prio)

def ring_extra(radii, mat=120, max_dmin=99.0):
    d = {}
    for r in radii:
        dmax = r - 0.5
        k = 0.5
        while k <= min(dmax, max_dmin):
            d[(k, dmax)] = mat
            k += 1.0
    return d

tests = [
    ("Comp1: Iron20 + r3 stone + r4..5 stone", dict(
        core_z2=3, core_upper=(2,2,0),
        r2_ortho=(3,3,2,2,0), r2_diag=(2,2,2,2,0),
        r3_0=(2,2,2,2,0), r3_1=(2,2,2,2,0),
        z0_extra=ring_extra([4,5], 2)
    )),
    ("Comp2: Iron20 + r3 chk(12) + r4..6 fb", dict(
        core_z2=3, core_upper=(2,12,12),
        r2_ortho=(3,3,2,12,12), r2_diag=(2,2,12,12,0),
        r3_0=(12,12,12,12,0), r3_1=(12,12,12,12,0),
        z0_extra=ring_extra([4,5,6], 120)
    )),
    ("Comp3: Iron roof+z1 + stone z0 + r3 stone + r4..6 stone", dict(
        core_z2=3, core_upper=(2,2,2),
        r2_ortho=(2,3,2,2,2), r2_diag=(2,2,2,2,0),
        r3_0=(2,2,2,2,0), r3_1=(2,2,2,2,0),
        z0_extra=ring_extra([4,5,6], 2, max_dmin=3.5)
    )),
    ("Comp4: Pure Stone r2+r3 + pruned ram r4..6 stone", dict(
        core_z2=2, core_upper=(2,2,2),
        r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2,0),
        r3_0=(2,2,2,2,0), r3_1=(2,2,2,2,0),
        z0_extra=ring_extra([4,5,6], 2, max_dmin=3.5)
    )),
    ("Comp5: Pure Stone r2+r3(z0..4) + pruned ram r4..7 chk", dict(
        core_z2=2, core_upper=(2,2,2),
        r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2,0),
        r3_0=(2,2,2,2,2), r3_1=(2,2,2,2,0),
        z0_extra=ring_extra([4,5,6,7], 12, max_dmin=4.5)
    )),
    ("Comp6: Iron12(roof+z1) + Stone r2/r3 + pruned ram r4..7", dict(
        core_z2=3, core_upper=(2,2,2),
        r2_ortho=(3,3,2,2,2), r2_diag=(2,2,2,2,0),
        r3_0=(2,2,2,2,0), r3_1=(2,2,2,2,0),
        z0_extra=ring_extra([4,5,6,7], 12, max_dmin=3.5)
    )),
    ("Comp7: All-3D-Checkerboard r2+r3 + Iron20 backstop!", dict(
        core_z2=3, core_upper=(12,12,12),
        r2_ortho=(3,3,12,12,12), r2_diag=(12,12,12,12,0),
        r3_0=(12,12,12,12,12), r3_1=(12,12,12,12,0),
        z0_extra=ring_extra([4,5,6,7], 12, max_dmin=4.5)
    )),
    ("Comp8: Stone core20 + All-3D-Checkerboard r2+r3+ram!", dict(
        core_z2=2, core_upper=(2,12,12),
        r2_ortho=(2,2,2,12,12), r2_diag=(2,12,12,12,0),
        r3_0=(12,12,12,12,12), r3_1=(12,12,12,12,0), r3_2=(12,12,12,12,0),
        z0_extra=ring_extra([4,5,6,7], 12, max_dmin=4.5)
    )),
]

for name, kw in tests:
    b = make_composite(**kw)
    diagnose(b, name)
