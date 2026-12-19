import math, random

# Check cell hit frequencies for boulders that WOULD hit the core vs all boulders, firepots, rams!
GX, GY, GZ = 24, 24, 10

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def rand_edge():
    e = random.randint(0, 3)
    p = random.uniform(0.5, 23.5)
    if e == 0: return 0.0, p
    if e == 1: return 24.0, p
    if e == 2: return p, 0.0
    return p, 24.0

def trace_parabola(x0, y0, tx, ty, h):
    a = 3.0 - 4.0 * h
    b = 4.0 * h - 2.5
    c = 0.5
    t_end = (-b - math.sqrt(b*b - 4*a*c)) / (2*a)
    ts = [0.0, t_end]
    dx, dy = tx - x0, ty - y0
    if abs(dx) > 1e-12:
        for k in range(25):
            t = (k - x0) / dx
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    if abs(dy) > 1e-12:
        for k in range(25):
            t = (k - y0) / dy
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    for k in range(1, 10):
        disc = b*b - 4*a*(c - k)
        if disc > 0:
            s = math.sqrt(disc)
            for t in ((-b + s)/(2*a), (-b - s)/(2*a)):
                if 1e-12 < t < t_end - 1e-12: ts.append(t)
    ts.sort()
    cells = []
    prev = None
    for i in range(len(ts)-1):
        if ts[i+1] - ts[i] < 1e-11: continue
        tm = 0.5*(ts[i] + ts[i+1])
        ix = int(math.floor(x0 + tm*dx))
        iy = int(math.floor(y0 + tm*dy))
        iz = int(math.floor((a*tm + b)*tm + c))
        if 0 <= ix < 24 and 0 <= iy < 24 and 0 <= iz < 10:
            cell = (ix, iy, iz)
            if cell != prev:
                cells.append(cell)
                prev = cell
    return cells

random.seed(0)
N = 20000
all_hits = {}
core_boulder_hits = {}
core_boulders = 0

for _ in range(N):
    x0, y0 = rand_edge()
    tx = 12.0 + random.gauss(0, 1.6)
    ty = 12.0 + random.gauss(0, 1.6)
    h = random.uniform(3.0, 9.0)
    cells = trace_parabola(x0, y0, tx, ty, h)
    hits_core = any(is_core(*c) for c in cells)
    for c in cells:
        all_hits[c] = all_hits.get(c, 0) + 1
    if hits_core:
        core_boulders += 1
        for c in cells:
            if is_core(*c): break
            core_boulder_hits[c] = core_boulder_hits.get(c, 0) + 1

print(f"Fraction of boulders that actually hit the bare core: {core_boulders/N:.4f}")
print("\nBy (chebyshev_r, z): avg all_boulder_hits per cell vs core_threatening_hits per cell (out of 20k):")
by_rz_all = {}
by_rz_core = {}
by_rz_cnt = {}
for x in range(24):
    for y in range(24):
        r = int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5) # 1 is core, 2 is ring around core, ..., 12 is edge
        for z in range(10):
            by_rz_cnt[(r, z)] = by_rz_cnt.get((r, z), 0) + 1
            by_rz_all[(r, z)] = by_rz_all.get((r, z), 0) + all_hits.get((x, y, z), 0)
            by_rz_core[(r, z)] = by_rz_core.get((r, z), 0) + core_boulder_hits.get((x, y, z), 0)

for r in range(1, 13):
    row = []
    for z in range(7):
        cnt = by_rz_cnt[(r, z)]
        a = by_rz_all[(r, z)] / N * 100 # % of boulders hitting this (r,z) ring total
        c = by_rz_core[(r, z)] / N * 100 # % of boulders hitting this (r,z) ring on way to core
        row.append(f"z{z}:{c:4.1f}/{a:4.1f}%")
    print(f"r={r:2d} | " + " ".join(row))
