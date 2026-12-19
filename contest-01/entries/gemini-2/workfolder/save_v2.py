from sim_py import Simulator, is_core, save_fort
import math

def euclid_r(x, y):
    return math.hypot(x - 11.5, y - 11.5)

def cheb_r(x, y):
    return int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5)

dr, mz, ram_r = 3.3, 4.0, 7
cell_map = {}
for x in range(1, 23):
    for y in range(1, 23):
        if is_core(x, y, 0): continue
        cr = cheb_r(x, y)
        if cr > ram_r: continue
        if cr <= 4:
            cell_map[(x, y, 0)] = 2
        elif (x + y) % 2 == 0:
            cell_map[(x, y, 0)] = 1

for x in range(24):
    for y in range(24):
        for z in range(10):
            if is_core(x, y, z): continue
            r = euclid_r(x, y)
            dz = max(0.0, z - 0.8)
            if (r / dr) ** 2 + (dz / mz) ** 2 <= 1.0:
                if (z == 0 and cheb_r(x, y) == 2 and (x in (11,12) or y in (11,12))) or (z == 2 and cheb_r(x, y) == 1):
                    cell_map[(x, y, z)] = 3
                else:
                    cell_map[(x, y, z)] = 2

blocks = [(x, y, z, t) for (x, y, z), t in cell_map.items()]
blocks.sort(key=lambda b: (euclid_r(b[0], b[1]), b[2]))
sim = Simulator(2000, seed=999)
sc, scores = sim.eval_blocks(blocks, return_scores=True)
cost = sum({1:1, 2:3, 3:14}[b[3]] for b in blocks)
se20 = (sum((s - sc)**2 for s in scores) / (len(scores) * 20)) ** 0.5
print(f"2000-siege mean: {sc:.3f} (20-siege SD: {se20:.2f}), cost={cost}, blocks={len(blocks)}")
save_fort(blocks)
