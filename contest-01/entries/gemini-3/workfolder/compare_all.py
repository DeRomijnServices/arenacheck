import json, math, os
from sim import Simulator, TYPE_TO_INT, save_fort
from diag_and_opt import diagnose

sim5000 = Simulator(n_sieges=5000, seed=987654321)

files = [
    "fort_sa.json",
    "fort_polished.json",
    "fort_copt.json",
    "fort_cfast.json",
]

loaded = []
for fn in files:
    if not os.path.exists(fn):
        continue
    data = json.load(open(fn))["blocks"]
    blocks = [(b["x"], b["y"], b["z"], TYPE_TO_INT[b["type"]]) for b in data]
    err, cost = sim5000.validate(blocks)
    avg, scs = sim5000.evaluate(blocks, return_scores=True)
    counts = {1: 0, 2: 0, 3: 0}
    for _, _, _, t in blocks:
        counts[t] = counts.get(t, 0) + 1
    print(f"{fn:22s} | err={err} cost={cost:3d} (rep={1000-cost:3d}) n={len(blocks):3d} W/S/I={counts[1]}/{counts[2]}/{counts[3]} | avg5000 = {avg:.4f}")
    if err == 0:
        loaded.append((avg, fn, blocks, scs, cost))

loaded.sort(reverse=True)
if loaded:
    best_avg, best_fn, best_b, best_scs, best_cost = loaded[0]
    print(f"\nWINNER on 5000 independent sieges: {best_fn} ({best_avg:.4f}, cost={best_cost}, repair_reserve={1000-best_cost})")
    for avg, fn, _, scs, _ in loaded[1:]:
        diffs = [a - b for a, b in zip(best_scs, scs)]
        md = sum(diffs) / len(diffs)
        vd = sum((d - md) ** 2 for d in diffs) / (len(diffs) - 1)
        se = math.sqrt(vd / len(diffs))
        print(f"  vs {fn:20s}: +{md:.4f} +/- {se:.4f} waves")
    diagnose(best_b, f"WINNER({best_fn})")
    save_fort(best_b, "fort.json")
    print("Saved WINNER to fort.json!")
