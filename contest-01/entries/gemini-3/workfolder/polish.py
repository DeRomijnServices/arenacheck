import json, math, time
from sim import Simulator, save_fort, TYPE_TO_INT

sim500 = Simulator(n_sieges=500, seed=31415926)
sim2000 = Simulator(n_sieges=2000, seed=27182818)

def load_fort(path):
    data = json.load(open(path))["blocks"]
    return [(b["x"], b["y"], b["z"], TYPE_TO_INT[b["type"]]) for b in data]

# Exhaustive coordinate polish around any symmetric or arbitrary fort!
CLASSES = []
for r in range(1, 12):
    dmax = r - 0.5
    max_z = 7 if r <= 4 else (3 if r == 5 else 0)
    k = 0.5
    while k <= dmax:
        for z in range(0, max_z + 1):
            if r == 1 and z in (0, 1): continue
            CLASSES.append((k, dmax, z))
        k += 1.0

CLASS_CELLS = {}
for ci, (dmin, dmax, z) in enumerate(CLASSES):
    cells = []
    for x in range(24):
        for y in range(24):
            if min(abs(x - 11.5), abs(y - 11.5)) == dmin and max(abs(x - 11.5), abs(y - 11.5)) == dmax:
                cells.append((x, y, z))
    CLASS_CELLS[ci] = cells

def fort_to_bd(blocks):
    return {(x, y, z): t for (x, y, z, t) in blocks}

def bd_to_blocks(bd, prio_fn=None):
    by_col = {}
    for (x, y, z), t in bd.items():
        by_col.setdefault((x, y), []).append((z, t))
    items = []
    for (x, y), zlist in by_col.items():
        zlist.sort()
        dmin = min(abs(x - 11.5), abs(y - 11.5))
        dmax = max(abs(x - 11.5), abs(y - 11.5))
        cur_max = -1e18
        for z, t in zlist:
            if prio_fn:
                rk = prio_fn(x, y, z, t, dmin, dmax)
            else:
                rk = dmax * 10.0 + dmin * 2.0 + z * 0.5
            if rk > cur_max:
                cur_max = rk
            items.append((cur_max, z, x, y, t))
    items.sort()
    return [(x, y, z, t) for (_, z, x, y, t) in items]

def apply_class(bd, ci, mat):
    new_bd = dict(bd)
    for (x, y, z) in CLASS_CELLS[ci]:
        new_bd.pop((x, y, z), None)
        if mat in (1, 2, 3):
            m = mat
        elif mat == 12:
            m = 1 if (x + y + z) % 2 == 0 else 2
        elif mat == 21:
            m = 2 if (x + y + z) % 2 == 0 else 1
        elif mat == 120:
            m = 2 if (x + 2 * y + z) % 5 == 0 else 1
        else:
            m = 0
        if m:
            new_bd[(x, y, z)] = m
    return new_bd

if __name__ == "__main__":
    b_comp4 = load_fort("fort.json")
    b_sa = load_fort("fort_sa.json")
    print(f"Comp4  sim500={sim500.evaluate(b_comp4):.4f} sim2000={sim2000.evaluate(b_comp4):.4f} cost={sim500.validate(b_comp4)[1]}")
    print(f"SA     sim500={sim500.evaluate(b_sa):.4f} sim2000={sim2000.evaluate(b_sa):.4f} cost={sim500.validate(b_sa)[1]}")

    best_blocks = b_sa if sim500.evaluate(b_sa) >= sim500.evaluate(b_comp4) else b_comp4
    best_bd = fort_to_bd(best_blocks)
    best_sc = sim500.evaluate(best_blocks)

    t0 = time.time()
    for rnd in range(3):
        improved = False
        for ci, (dmin, dmax, z) in enumerate(CLASSES):
            if time.time() - t0 > 22.0:
                break
            choices = [0, 1, 2, 12, 120] if (z == 0 and dmax >= 4.5) else [0, 1, 2, 3, 12, 21]
            for mat in choices:
                cand_bd = apply_class(best_bd, ci, mat)
                if not cand_bd: continue
                cand_b = bd_to_blocks(cand_bd)
                err, cost = sim500.validate(cand_b)
                if err != 0: continue
                sc = sim500.evaluate(cand_b)
                if sc > best_sc + 1e-6:
                    best_sc = sc
                    best_bd = cand_bd
                    best_blocks = cand_b
                    improved = True
                    print(f"  [Polish r{rnd}] {CLASSES[ci]} -> mat={mat}: sim500={sc:.4f} cost={cost}")
        if not improved or time.time() - t0 > 22.0:
            break

    # Test several repair priority orderings on sim500!
    prios = {
        "radial_default": lambda x, y, z, t, dmin, dmax: dmax * 10.0 + dmin * 2.0 + z * 0.5,
        "roof_and_core_first_ram_before_outer": lambda x, y, z, t, dmin, dmax: (
            0.0 if (dmax == 0.5 and z <= 3) else
            1.0 + z*0.1 if (dmax == 1.5 and dmin == 0.5 and z <= 2) else
            5.0 + dmax if (z == 0 and dmax >= 3.5) else
            20.0 + dmax * 5.0 + dmin + z * 0.5
        ),
        "strict_efficiency": lambda x, y, z, t, dmin, dmax: (
            0.0 if (dmax == 0.5 and z == 2) else
            1.0 if (dmax == 0.5 and z == 3) else
            2.0 + z*0.1 if (dmax == 1.5 and dmin == 0.5 and z <= 3) else
            4.0 + z*0.1 if (dmax == 1.5 and dmin == 1.5 and z <= 3) else
            10.0 + dmax * 5.0 + dmin + z * 0.2
        ),
    }
    best_p_name = "radial_default"
    for pname, pfn in prios.items():
        cb = bd_to_blocks(best_bd, pfn)
        sc = sim500.evaluate(cb)
        print(f"  Prio {pname:38s}: sim500={sc:.4f}")
        if sc > best_sc:
            best_sc = sc
            best_blocks = cb
            best_p_name = pname

    # Paired 2000-siege evaluation vs Comp4 and SA!
    candidates = [("Comp4", b_comp4), ("SA", b_sa), (f"Polished({best_p_name})", best_blocks)]
    best_2000 = -1
    winner_name = ""
    winner_blocks = None
    scores_map = {}
    for name, b in candidates:
        avg, scs = sim2000.evaluate(b, return_scores=True)
        err, cost = sim2000.validate(b)
        scores_map[name] = scs
        print(f"FINAL 2000-siege | {name:28s}: avg={avg:.4f}, err={err}, cost={cost}, n={len(b)}")
        if err == 0 and avg > best_2000:
            best_2000 = avg
            winner_name = name
            winner_blocks = b

    # Paired SE vs Comp4
    s0 = scores_map["Comp4"]
    sw = scores_map[winner_name]
    diffs = [a - b for a, b in zip(sw, s0)]
    mean_d = sum(diffs) / len(diffs)
    var_d = sum((d - mean_d) ** 2 for d in diffs) / (len(diffs) - 1)
    se_d = math.sqrt(var_d / len(diffs))
    print(f"Winner: {winner_name} (+{mean_d:.4f} +/- {se_d:.4f} waves over Comp4 on 2000 paired sieges!)")
    save_fort(winner_blocks, "fort_polished.json")
