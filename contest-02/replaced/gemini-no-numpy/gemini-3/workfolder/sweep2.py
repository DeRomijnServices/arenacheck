from sim import generate_siege, validate_fort, COST
from fastsim import FastEvaluator

sieges = [generate_siege(7000 + i) for i in range(150)]
fe = FastEvaluator(sieges)


def eval_b(b_dict, name):
    def col_prio(x, y):
        dmax = max(abs(x - 11.5), abs(y - 11.5))
        dmin = min(abs(x - 11.5), abs(y - 11.5))
        if dmax == 0.5: return (0, 0)
        if dmax <= 2.5: return (1, dmax + dmin)
        if dmax == 3.5: return (2, dmin)
        return (3, dmin * 10 + dmax)
    items = sorted(b_dict.items(), key=lambda kv: (col_prio(kv[0][0], kv[0][1]), kv[0][2]))
    fort = {"blocks": [{"x": x, "y": y, "z": z, "type": t} for (x, y, z), t in items]}
    ok, msg = validate_fort(fort)
    if not ok:
        return -1, fort
    ob = [(x, y, z, t) for (x, y, z), t in items]
    avg, scores = fe.eval_blocks(ob, return_scores=True)
    cost = sum(COST[t] for _, t in items)
    print(f"{name:<48} | avg={avg:6.3f} (min={min(scores):2d}, p50={sorted(scores)[75]:2d}, max={max(scores):2d}) | cost={cost:4d} rep={1000-cost:3d}")
    return avg, fort


# Test compact ram belt (r=4.5..7.5 or 4.5..8.5) + stone wall/canopy WITH substantial repair coins!
for ram_rings in [(4.5, 7.5), (4.5, 8.5), (5.5, 8.5)]:
    for card_stone in (True, False):
        for wall_h in (4, 5, 6, 7):
            for has_canopy in (False, True):
                b = {}
                # Core top tower
                for x in (11, 12):
                    for y in (11, 12):
                        for z in range(2, wall_h + 1):
                            b[(x, y, z)] = "stone"
                # r=3.5 wall (tapered on corners to save coins!)
                for x in range(8, 16):
                    for y in range(8, 16):
                        dmax = max(abs(x - 11.5), abs(y - 11.5))
                        dmin = min(abs(x - 11.5), abs(y - 11.5))
                        if dmax == 3.5:
                            h_col = wall_h if dmin <= 2.5 else max(3, wall_h - 1)
                            for z in range(h_col):
                                b[(x, y, z)] = "stone"
                if has_canopy:
                    # Bridge across z=2,3 between core top (11..12) and r=3.5 wall!
                    # Every cell in 9..14 x 9..14 at z=2 is within <=2 steps of EITHER core top OR r=3.5 z=2!
                    for x in range(9, 15):
                        for y in range(9, 15):
                            if x in (11, 12) and y in (11, 12):
                                continue
                            b[(x, y, 2)] = "stone"
                            if max(abs(x - 11.5), abs(y - 11.5)) == 1.5:
                                b[(x, y, 3)] = "stone"
                # Compact ram belt
                for x in range(24):
                    for y in range(24):
                        dmax = max(abs(x - 11.5), abs(y - 11.5))
                        dmin = min(abs(x - 11.5), abs(y - 11.5))
                        if ram_rings[0] <= dmax <= ram_rings[1]:
                            if card_stone and dmin <= 1.5 and dmax <= 7.5:
                                b[(x, y, 0)] = "stone"
                            else:
                                b[(x, y, 0)] = "wood"
                cost = sum(COST[t] for t in b.values())
                if cost <= 1000:
                    eval_b(b, f"r{ram_rings}_cs{int(card_stone)}_h{wall_h}_can{int(has_canopy)}")
