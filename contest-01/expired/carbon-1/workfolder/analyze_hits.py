import math, random

def sample_edge():
    e = random.randint(0, 3)
    u = random.uniform(0.5, 23.5)
    if e == 0: return 0.0, u
    if e == 1: return 24.0, u
    if e == 2: return u, 0.0
    return u, 24.0

def trace(x0, y0, z0, vx, vy, a, b, t_end):
    ts = [0.0, t_end]
    if abs(vx) > 1e-12:
        for k in range(25):
            t = (k - x0) / vx
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    if abs(vy) > 1e-12:
        for k in range(25):
            t = (k - y0) / vy
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    if abs(a) > 1e-12:
        for k in range(11):
            c = z0 - k
            disc = b*b - 4*a*c
            if disc > 0:
                sd = math.sqrt(disc)
                for t in ((-b - sd)/(2*a), (-b + sd)/(2*a)):
                    if 1e-12 < t < t_end - 1e-12: ts.append(t)
    ts.sort()
    cells = []
    prev = None
    for i in range(len(ts) - 1):
        if ts[i+1] - ts[i] < 1e-11: continue
        tm = 0.5 * (ts[i] + ts[i+1])
        ix = math.floor(x0 + vx * tm)
        iy = math.floor(y0 + vy * tm)
        iz = math.floor((a * tm + b) * tm + z0)
        if ix < 0 or ix >= 24 or iy < 0 or iy >= 24 or iz < 0:
            break
        if iz >= 10: continue
        c = (ix, iy, iz)
        if c != prev:
            cells.append(c)
            prev = c
    return cells

def is_core(c):
    return c[0] in (11, 12) and c[1] in (11, 12) and c[2] in (0, 1)

def ring_dist(x, y):
    # Chebyshev distance from core [11..12, 11..12]: 1 means adjacent ring 10..13
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return max(dx, dy)

random.seed(123)
N = 40000
core_hits = 0
# By (ring_dist, z): [core_bound_boulder, waste_boulder, firepot_any]
stats = {}

for _ in range(N):
    x0, y0 = sample_edge()
    x1 = random.gauss(12.0, 1.6)
    y1 = random.gauss(12.0, 1.6)
    hm = random.uniform(3.0, 9.0)
    a = 3.0 - 4.0 * hm
    b = 4.0 * hm - 2.5
    t_end = (-b - math.sqrt(b*b - 2.0*a)) / (2.0 * a)
    cells = trace(x0, y0, 0.5, x1 - x0, y1 - y0, a, b, t_end)
    hit_idx = next((i for i, c in enumerate(cells) if is_core(c)), None)
    if hit_idx is not None:
        core_hits += 1
        for c in cells[:hit_idx]:
            key = (ring_dist(c[0], c[1]), c[2])
            stats.setdefault(key, [0, 0, 0])[0] += 1
    else:
        for c in cells:
            key = (ring_dist(c[0], c[1]), c[2])
            stats.setdefault(key, [0, 0, 0])[1] += 1

for _ in range(N):
    x0, y0 = sample_edge()
    x1 = random.gauss(12.0, 2.4)
    y1 = random.gauss(12.0, 2.4)
    hm = random.uniform(3.0, 9.0)
    a = 3.0 - 4.0 * hm
    b = 4.0 * hm - 2.5
    t_end = (-b - math.sqrt(b*b - 2.0*a)) / (2.0 * a)
    cells = trace(x0, y0, 0.5, x1 - x0, y1 - y0, a, b, t_end)
    for c in cells:
        if is_core(c): break
        key = (ring_dist(c[0], c[1]), c[2])
        stats.setdefault(key, [0, 0, 0])[2] += 1

print(f"Core hit fraction by unobstructed boulders: {core_hits}/{N} = {core_hits/N:.4f}")
print("Ring  z | CoreBould  WasteBould  Efficiency | FirePotHits (out of 40k)")
for r in range(0, 12):
    for z in range(0, 6):
        cb, wb, fp = stats.get((r, z), [0, 0, 0])
        if cb + wb + fp > 20:
            eff = cb / max(1, cb + wb)
            print(f"r={r:2d} z={z} | {cb:9d}  {wb:10d}     {eff:6.1%} | {fp:9d}")
