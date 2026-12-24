import sim_lib

sim_lib.init_sieges(500, 42)


def make_box_fort(r_in, r_out, z_wall, z_core, mat_wall=2, mat_core=2, mat_ground=2):
    # Core is 11..12. Ring at distance d from core means x in (11-d)..(12+d)
    # Note z=0 forbidden for 9<=x<=14 and 9<=y<=14 (which is d=1 and d=2).
    # Wait! Look closely at "both x and y are between 9 and 14 inclusive":
    # At x=8, y=11..12 -> d_x = 3, d_y = 0 -> ALLOWED at z=0!
    blocks = []
    seen = set()

    def add(x, y, z, t):
        if (x, y, z) in seen:
            return
        if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
            return
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return
        if not (0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10):
            return
        seen.add((x, y, z))
        blocks.append((x, y, z, t))

    # Core pillar first (bottom-up for repair!)
    for z in range(2, z_core):
        for x in (11, 12):
            for y in (11, 12):
                add(x, y, z, mat_core)

    # Walls bottom-up!
    for d in range(r_in, r_out + 1):
        lo = 11 - d
        hi = 12 + d
        for z in range(0, z_wall):
            for x in range(lo, hi + 1):
                for y in range(lo, hi + 1):
                    if x in (lo, hi) or y in (lo, hi):
                        t = mat_ground if z == 0 else mat_wall
                        add(x, y, z, t)
    return blocks


for zw in [6, 7, 8, 9, 10]:
    for zc in [4, 6, 8, 10]:
        for mat in [1, 2]:
            b = make_box_fort(3, 3, zw, zc, mat, 2, 2)
            c = sim_lib.total_cost(b)
            if c <= 1000 and sim_lib.validate(b) == 0:
                avg = sim_lib.evaluate(b, 500)
                print(f"d=3 zw={zw} zc={zc} mat={mat} n={len(b)} cost={c} -> {avg:.2f}")
