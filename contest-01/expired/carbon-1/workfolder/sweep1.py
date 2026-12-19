import sim_py

def ring_r(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

def euclid_r(x, y):
    cx, cy = x + 0.5 - 12.0, y + 0.5 - 12.0
    return (cx*cx + cy*cy) ** 0.5

# Test tighter cylindrical shells of varying radius, height, material, and repair budget!
def make_fort(rad_xy=2.6, h_center=5, h_slope=0.8, ram_rings=(), core_iron=False, wood_cap=False):
    blocks = []
    # Sort z ascending, inner to outer so core neighbors ALWAYS repair first!
    coords = []
    for x in range(24):
        for y in range(24):
            er = euclid_r(x, y)
            if er <= rad_xy:
                zmax = int(round(h_center - h_slope * max(0.0, er - 0.8)))
                for z in range(0, max(0, zmax) + 1):
                    if x in (11, 12) and y in (11, 12) and z in (0, 1):
                        continue
                    coords.append((z, er, x, y))
    # Sort by z ascending FIRST? Wait: if (x,y,0) is before (x,y,1), can we prioritize inner columns (small er) BEFORE outer columns?!
    # YES!! Sorting by (er, z) ALSO keeps (x,y,z-1) strictly before (x,y,z) because er is the SAME for the whole column (x,y)!!
    # WHOA!! Think about that: sorting by (er, z) guarantees bottom-up order within EVERY column AND repairs inner core-adjacent columns BEFORE outer columns when coins run low!!
    coords.sort(key=lambda t: (round(t[1], 3), t[0]))
    seen = set()
    for z, er, x, y in coords:
        t = "stone"
        if core_iron and er < 1.6 and z <= 2:
            t = "iron"
        blocks.append({"x": x, "y": y, "z": z, "type": t})
        seen.add((x, y, z))

    # Add z=0 ram rings (outside the main shell)
    ram_cells = []
    for r, mode in ram_rings:
        for x in range(24):
            for y in range(24):
                if (x, y, 0) in seen: continue
                if ring_r(x, y) == r:
                    in_cross = (10 <= x <= 13) or (10 <= y <= 13)
                    if mode == "all_wood":
                        if (x + y) % 2 == 0 or in_cross:
                            ram_cells.append((euclid_r(x, y), x, y, "wood"))
                    elif mode == "cross_stone_diag_wood":
                        if in_cross:
                            ram_cells.append((euclid_r(x, y), x, y, "stone"))
                        elif (x + y) % 2 == 0:
                            ram_cells.append((euclid_r(x, y), x, y, "wood"))
                    elif mode == "full_wood_firebreak":
                        t = "stone" if (x + y) % 3 == 0 and in_cross else "wood"
                        ram_cells.append((euclid_r(x, y), x, y, t))
                    elif mode == "all_stone":
                        ram_cells.append((euclid_r(x, y), x, y, "stone"))
    ram_cells.sort()
    for _, x, y, t in ram_cells:
        blocks.append({"x": x, "y": y, "z": 0, "type": t})
        seen.add((x, y, 0))
    return blocks

best = (0, None, "")
for rad in [1.9, 2.3, 2.6, 3.0, 3.4, 3.9]:
    for hc in [4, 5, 6, 7]:
        for hs in [0.5, 0.9, 1.3]:
            for ci in [False, True]:
                for rmode in [
                    [],
                    [(5, "cross_stone_diag_wood"), (7, "all_wood"), (9, "all_wood")],
                    [(4, "cross_stone_diag_wood"), (6, "cross_stone_diag_wood"), (8, "all_wood"), (9, "all_wood"), (10, "all_wood")],
                ]:
                    b = make_fort(rad, hc, hs, rmode, ci)
                    rc, msg, cost = sim_py.validate(b)
                    if rc != 0: continue
                    mean, se, _ = sim_py.evaluate(b, nruns=200, seed=777)
                    if mean > best[0]:
                        best = (mean, b, f"rad={rad} hc={hc} hs={hs} ci={ci} rm={len(rmode)} cost={cost} n={len(b)}")
                        print(f"NEW BEST: {mean:.3f} +- {se:.3f} | {best[2]}")
