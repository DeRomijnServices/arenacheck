import math, random
from analyze import rand_edge, trace_parabola, is_core

random.seed(0)
N = 30000
before_core = {}
miss_core_hits = {}

for _ in range(N):
    x0, y0 = rand_edge()
    tx = 12.0 + random.gauss(0, 1.6)
    ty = 12.0 + random.gauss(0, 1.6)
    h = random.uniform(3.0, 9.0)
    cells = trace_parabola(x0, y0, tx, ty, h)
    hits_core = any(is_core(*c) for c in cells)
    if hits_core:
        for c in cells:
            if is_core(*c): break
            before_core[c] = before_core.get(c, 0) + 1
    else:
        for c in cells:
            miss_core_hits[c] = miss_core_hits.get(c, 0) + 1

# Group symmetric cells by (min_d, max_d, z) where dx = abs(x-11.5), dy = abs(y-11.5)
groups = {}
for x in range(6, 18):
    for y in range(6, 18):
        d1 = min(abs(x - 11.5), abs(y - 11.5))
        d2 = max(abs(x - 11.5), abs(y - 11.5))
        for z in range(6):
            if is_core(x, y, z): continue
            k = (d1, d2, z)
            b = before_core.get((x, y, z), 0)
            m = miss_core_hits.get((x, y, z), 0)
            if k not in groups: groups[k] = [0, 0, 0]
            groups[k][0] += 1
            groups[k][1] += b
            groups[k][2] += m

print("Cell symmetry class (d_min, d_max, z) [count] | save_hits% | waste_hits% | efficiency")
for k in sorted(groups.keys(), key=lambda k: (k[1], k[0], k[2])):
    if k[1] > 3.5: continue
    cnt, b, m = groups[k]
    eff = b / (b + m) if (b + m) > 0 else 0
    print(f"({k[0]:3.1f}, {k[1]:3.1f}, z={k[2]}) [{cnt:2d} cells] | save={b/N*100:5.2f}% | waste={m/N*100:5.2f}% | eff={eff*100:5.1f}%")
