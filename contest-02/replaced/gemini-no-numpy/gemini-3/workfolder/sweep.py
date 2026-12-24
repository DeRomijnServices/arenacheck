from sim import generate_siege, validate_fort, COST
from fastsim import FastEvaluator

sieges = [generate_siege(7000 + i) for i in range(150)]
fe = FastEvaluator(sieges)


def test_design(b_dict, name, priority_fn=None):
    if priority_fn is None:
        # Crucial: repair order must have z-1 before z for any (x,y), AND prioritize core & inner defenses!
        # Since repair of (x,y,z) ONLY depends on (x,y,z-1), we can sort by (column_priority(x,y), z)!!
        def col_prio(x, y):
            dmax = max(abs(x - 11.5), abs(y - 11.5))
            dmin = min(abs(x - 11.5), abs(y - 11.5))
            if dmax == 0.5:
                return (0, 0)  # Core top tower FIRST!
            if dmax <= 2.5:
                return (1, dmax + dmin)
            if dmax == 3.5:
                return (2, dmin)  # r=3.5 wall next (cardinal before corners)
            # Ram belt: prioritize cardinal corridors!
            return (3, dmin * 10 + dmax)
        items = sorted(b_dict.items(), key=lambda kv: (col_prio(kv[0][0], kv[0][1]), kv[0][2]))
    else:
        items = sorted(b_dict.items(), key=priority_fn)

    fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in items]}
    ok, msg = validate_fort(fort)
    if not ok:
        print(f"INVALID {name}: {msg}")
        return -1, fort
    ob = [(x, y, z, t) for (x, y, z), t in items]
    avg, scores = fe.eval_blocks(ob, return_scores=True)
    cost = sum(COST[t] for _, t in items)
    print(f"{name:<44} | avg={avg:6.3f} (min={min(scores):2d}, p50={sorted(scores)[75]:2d}, max={max(scores):2d}) | cost={cost:4d} rep={1000-cost:3d}")
    return avg, fort


# Family 1: 100% Repairable r=3.5 wall + Core tower + Smart Ram Belt (varying materials & heights!)
for wall_mode in ("checker", "wood_stonecap", "stone", "wood"):
    for wall_h in (6, 7, 8):
        for ram_mode in ("slim_cardinal", "med_belt", "heavy_belt"):
            b = {}
            # Core tower z=2..wall_h+1
            for x in (11, 12):
                for y in (11, 12):
                    for z in range(2, min(10, wall_h + 2)):
                        if z == 2:
                            b[(x, y, z)] = "iron" if wall_mode != "stone" else "stone"
                        elif wall_mode == "checker":
                            b[(x, y, z)] = "wood" if (x + y + z) % 2 == 0 else "stone"
                        elif wall_mode == "wood_stonecap":
                            b[(x, y, z)] = "stone" if z >= wall_h else "wood"
                        else:
                            b[(x, y, z)] = wall_mode

            # r=3.5 wall
            for x in range(8, 16):
                for y in range(8, 16):
                    if max(abs(x - 11.5), abs(y - 11.5)) == 3.5:
                        for z in range(wall_h):
                            if wall_mode == "checker":
                                b[(x, y, z)] = "wood" if (x + y + z) % 2 == 0 else "stone"
                            elif wall_mode == "wood_stonecap":
                                b[(x, y, z)] = "stone" if (z == wall_h - 1 or (x + y + z) % 3 == 0) else "wood"
                            else:
                                b[(x, y, z)] = wall_mode

            # Ram belt in dead zone r=4.5..10.5
            for x in range(24):
                for y in range(24):
                    dmax = max(abs(x - 11.5), abs(y - 11.5))
                    dmin = min(abs(x - 11.5), abs(y - 11.5))
                    if ram_mode == "slim_cardinal":
                        # Only r=5.5..10.5: stone on dmin<=1.5, wood on rest of r=7.5..10.5
                        if 6.5 <= dmax <= 10.5:
                            if dmin <= 1.5:
                                b[(x, y, 0)] = "stone" if dmax <= 9.5 else "wood"
                            elif dmax >= 7.5:
                                b[(x, y, 0)] = "wood"
                    elif ram_mode == "med_belt":
                        if 5.5 <= dmax <= 10.5:
                            if dmin <= 1.5:
                                b[(x, y, 0)] = "stone"
                            else:
                                b[(x, y, 0)] = "wood"
                    elif ram_mode == "heavy_belt":
                        if 4.5 <= dmax <= 10.5:
                            if dmin <= 1.5:
                                b[(x, y, 0)] = "stone"
                            elif dmin <= 2.5 and dmax >= 6.5:
                                b[(x, y, 0)] = "stone"
                            elif dmax >= 5.5:
                                b[(x, y, 0)] = "wood"

            cost = sum(COST[t] for t in b.values())
            if cost <= 1000:
                test_design(b, f"F1_{wall_mode}_h{wall_h}_{ram_mode}")
