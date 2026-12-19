import json
from sim import Simulator, TYPE_TO_INT
from diag_and_opt import diagnose

data = json.load(open("fort_polished.json"))["blocks"]
blocks = [(b["x"], b["y"], b["z"], TYPE_TO_INT[b["type"]]) for b in data]
sim = Simulator(400, 20261219)
avg, scs = sim.evaluate(blocks, return_scores=True)
diagnose(blocks, "fort_polished")

hist = {}
for s in scs:
    hist[s] = hist.get(s, 0) + 1
print("Wave survival histogram (400 sieges):", sorted(hist.items()))

# Count initial cost by radius!
by_r = {}
COST = {1: 1, 2: 3, 3: 14}
HP = {1: 30, 2: 80, 3: 240}
for x, y, z, t in blocks:
    r = int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5)
    by_r[r] = by_r.get(r, 0) + COST[t]
print("Initial cost by Chebyshev ring r:", sorted(by_r.items()), "Total:", sum(by_r.values()))
