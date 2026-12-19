import math, random

def is_core(x, y, z):
    return z <= 1 and 11 <= x <= 12 and 11 <= y <= 12

def trace_parabola(x0, y0, xt, yt, h_mid):
    dx = xt - x0
    dy = yt - y0
    b = 4.0 * h_mid - 2.5
    a = 3.0 - 4.0 * h_mid
    disc = b * b - 2.0 * a
    t_end = (-b - math.sqrt(disc)) / (2.0 * a)
    t_start = 0.0
    if abs(dx) > 1e-12:
        tx0, tx1 = (0.0 - x0)/dx, (24.0 - x0)/dx
        if tx0 > tx1: tx0, tx1 = tx1, tx0
        t_start = max(t_start, tx0)
        t_end = min(t_end, tx1)
    if abs(dy) > 1e-12:
        ty0, ty1 = (0.0 - y0)/dy, (24.0 - y0)/dy
        if ty0 > ty1: ty0, ty1 = ty1, ty0
        t_start = max(t_start, ty0)
        t_end = min(t_end, ty1)
    if t_start >= t_end:
        return []
    ts = [t_start, t_end]
    if abs(dx) > 1e-12:
        for k in range(1, 24):
            t = (k - x0)/dx
            if t_start < t < t_end: ts.append(t)
    if abs(dy) > 1e-12:
        for k in range(1, 24):
            t = (k - y0)/dy
            if t_start < t < t_end: ts.append(t)
    for k in range(1, 10):
        d = b*b - 4*a*(0.5 - k)
        if d > 0:
            sd = math.sqrt(d)
            for t in ((-b + sd)/(2*a), (-b - sd)/(2*a)):
                if t_start < t < t_end: ts.append(t)
    ts.sort()
    out = []
    prev = None
    for i in range(len(ts)-1):
        if ts[i+1] - ts[i] <= 1e-11: continue
        tm = 0.5*(ts[i] + ts[i+1])
        ix = max(0, min(23, int(math.floor(x0 + dx*tm))))
        iy = max(0, min(23, int(math.floor(y0 + dy*tm))))
        iz = int(math.floor(a*tm*tm + b*tm + 0.5))
        if 0 <= iz <= 9:
            c = (-1, -1, -1) if is_core(ix, iy, iz) else (ix, iy, iz)
            if c != prev:
                out.append(c)
                prev = c
                if c == (-1, -1, -1):
                    break
    return out

rng = random.Random(42)
total_b = 0
core_b = 0
cell_core_hits = {}
cell_miss_hits = {}
# Also track LAST cell before core!
entry_core_hits = {}

for _ in range(20000):
    e = rng.randint(0, 3)
    p = rng.uniform(0.5, 23.5)
    x0, y0 = [(0.0, p), (24.0, p), (p, 0.0), (p, 24.0)][e]
    xt = 12.0 + rng.gauss(0, 1.6)
    yt = 12.0 + rng.gauss(0, 1.6)
    hm = rng.uniform(3.0, 9.0)
    path = trace_parabola(x0, y0, xt, yt, hm)
    total_b += 1
    hits_core = path and path[-1] == (-1, -1, -1)
    if hits_core:
        core_b += 1
        if len(path) >= 2:
            c = path[-2]
            entry_core_hits[c] = entry_core_hits.get(c, 0) + 1
        for c in path[:-1]:
            cell_core_hits[c] = cell_core_hits.get(c, 0) + 1
    else:
        for c in path:
            cell_miss_hits[c] = cell_miss_hits.get(c, 0) + 1

print(f"Core-hitting boulders: {core_b}/{total_b} = {core_b/total_b:.3%}")

# Aggregate by (chebyshev_r, z) where core is r=0.5 (x in 11..12 -> r = int(max(|x-11.5|, |y-11.5|) + 0.5))
# So x in 11..12 -> r=1 (core at z=0,1; roof at z>=2)
# x in 10..13 -> r=2 (1st ring around core)
# x in 9..14 -> r=3 (2nd ring around core)
print("\nPer-cell hit rate (%) by Chebyshev ring r (1=above core, 2=adj ring 10..13, 3=9..14, 4=8..15) and z:")
print(" (core_hit% / waste_hit% / ratio core/(core+waste))")
for r in range(1, 7):
    cells = [(x, y) for x in range(24) for y in range(24)
             if int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5) == r]
    row = f"r={r} ({len(cells):2d} xy): "
    for z in range(0, 7):
        valid = [(x, y, z) for (x, y) in cells if not is_core(x, y, z)]
        if not valid:
            row += f"z{z}:CORE          "
            continue
        ch = sum(cell_core_hits.get(c, 0) for c in valid) / len(valid) / total_b * 100
        mh = sum(cell_miss_hits.get(c, 0) for c in valid) / len(valid) / total_b * 100
        rat = ch / (ch + mh) if (ch + mh) > 0 else 0
        row += f"z{z}:{ch:4.2f}/{mh:4.2f}({rat:.2f}) "
    print(row)
