import math
import sim_lib

sim_lib.init_sieges(300, 42)


def build_tight_fort(
    r_max=3.5,
    z_top=6,
    base_z1_mat=3,     # iron (3) or stone (2) at unrepairable z=1 overhang!
    pillar_mat=2,      # support pillars at d=3 z=0,1
    shell_mat=2,       # upper repairable shell stone (2) or wood (1)
    core_mat=2,
    ram_rings=6,       # number of z=0 ram rings outside d=3
    ram_mat=1,         # wood (1) or stone (2) for ram rings
    cone_slope=0.7,
):
    blocks = []
    seen = set()

    def add(x, y, z, t):
        if (x, y, z) in seen or t == 0:
            return
        if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
            return
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return
        if not (0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10):
            return
        seen.add((x, y, z))
        blocks.append((x, y, z, t))

    # Distance from 2x2 core [11..12]x[11..12]
    def core_dist(x, y):
        dx = max(0, 11 - x, x - 12)
        dy = max(0, 11 - y, y - 12)
        return math.hypot(dx, dy), max(dx, dy)

    # IMPORTANT: Order in blocks = repair priority! And bottom-up (z=0 -> 9) so columns rebuild in 1 pass!
    # 1. Support pillars at d=3 (x in 8,15 for y in 9..14, y in 8,15 for x in 9..14) z=0,1
    for z in (0, 1):
        for x in range(8, 16):
            for y in range(8, 16):
                _, cheb = core_dist(x, y)
                if cheb == 3 and (9 <= x <= 14 or 9 <= y <= 14):
                    add(x, y, z, pillar_mat)

    # 2. Overhanging z=1 floor over 9..14 x 9..14 (except corners (9,9),(9,14),(14,9),(14,14) if >2 steps?
    # Wait: (9,9,1) is 1 step from (8,9,1) AND (9,8,1)! (10,10,1) is 2 steps from (8,10,1)->(9,10,1)->(10,10,1)!
    # ALL cells in 9..14 x 9..14 at z=1 have <= 2 steps from those d=3 pillars!)
    for x in range(9, 15):
        for y in range(9, 15):
            edist, _ = core_dist(x, y)
            if edist <= r_max:
                add(x, y, 1, base_z1_mat)

    # 3. Core column + Tight dome z = 2..z_top, sorted by distance to core (innermost repaired first!) and z ascending!
    dome_cells = []
    for z in range(0, z_top + 1):
        for x in range(0, 24):
            for y in range(0, 24):
                edist, cheb = core_dist(x, y)
                if edist <= r_max:
                    # Cone tapering with height z? Wait: steeper rays come from higher up!
                    # Let's check height ceiling as function of edist:
                    max_z_here = z_top - int(cone_slope * edist)
                    if z <= max_z_here:
                        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                            continue
                        if 11 <= x <= 12 and 11 <= y <= 12 and z <= 1:
                            continue
                        t = core_mat if cheb == 0 else shell_mat
                        dome_cells.append((z, edist, x, y, t))
    # Sort by z ascending FIRST (so lower blocks are repaired before upper blocks in the same pass!),
    # or sort columns by edist ascending and within each column z ascending!
    # WAIT: Look! Repair only checks `(x, y, z-1)` (same x,y, one z below)!
    # So sorting by `(edist, x, y, z)` repairs INNERMOST COLUMNS completely bottom-up FIRST before outer columns!!
    dome_cells.sort(key=lambda item: (item[1], item[2], item[3], item[0]))
    for z, edist, x, y, t in dome_cells:
        add(x, y, z, t)

    # 4. Ram rings at z=0: ONLY cells along rays from grid edges to [11.1, 12.9]^2, or Euclidean circles!
    ram_cells = []
    for x in range(0, 24):
        for y in range(0, 24):
            if 9 <= x <= 14 and 9 <= y <= 14:
                continue
            edist, cheb = core_dist(x, y)
            if edist <= 2.5 + ram_rings:
                ram_cells.append((edist, x, y))
    ram_cells.sort()
    for edist, x, y in ram_cells:
        add(x, y, 0, ram_mat)

    return blocks


best = (0, None, "")
for r_max in [2.3, 2.9, 3.3, 3.7, 4.2]:
    for z_top in [5, 6, 7, 8]:
        for cone_slope in [-0.5, 0.0, 0.5, 0.8]:
            for base_mat in [2, 3]:
                for shell_mat in [1, 2]:
                    for ram_rings in [3, 5, 7]:
                        b = build_tight_fort(
                            r_max=r_max,
                            z_top=z_top,
                            base_z1_mat=base_mat,
                            pillar_mat=base_mat,
                            shell_mat=shell_mat,
                            core_mat=2,
                            ram_rings=ram_rings,
                            ram_mat=1,
                            cone_slope=cone_slope,
                        )
                        c = sim_lib.total_cost(b)
                        if c <= 1000 and sim_lib.validate(b) == 0:
                            avg = sim_lib.evaluate(b, 200)
                            if avg > best[0]:
                                desc = f"r={r_max} zt={z_top} cs={cone_slope} bm={base_mat} sm={shell_mat} rr={ram_rings} cost={c}(rep={1000-c})"
                                best = (avg, b, desc)
                                print(f"NEW BEST: {avg:.2f} | {desc}")
