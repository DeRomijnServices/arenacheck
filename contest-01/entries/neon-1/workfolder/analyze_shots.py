import ctypes
import math
from sim import lib, Simulator

# Let's write a quick Python script using exact same math as sim.c to analyze shot statistics
import random

def trace_parabola(sx, sy, tx, ty, h):
    a = 3.0 - 4.0 * h
    b = 4.0 * h - 2.5
    c = 0.5
    t_end = (-b - math.sqrt(b*b - 4*a*c)) / (2*a)
    ts = [0.0, t_end]
    dx, dy = tx - sx, ty - sy
    if abs(dx) > 1e-12:
        lo = max(0, int(math.floor(min(sx, sx + t_end*dx))))
        hi = min(24, int(math.ceil(max(sx, sx + t_end*dx))))
        for xi in range(lo, hi + 1):
            t = (xi - sx) / dx
            if 0 < t < t_end: ts.append(t)
    if abs(dy) > 1e-12:
        lo = max(0, int(math.floor(min(sy, sy + t_end*dy))))
        hi = min(24, int(math.ceil(max(sy, sy + t_end*dy))))
        for yi in range(lo, hi + 1):
            t = (yi - sy) / dy
            if 0 < t < t_end: ts.append(t)
    for zi in range(1, 11):
        d2 = b*b - 4*a*(c - zi)
        if d2 > 0:
            s = math.sqrt(d2)
            for t in ((-b + s)/(2*a), (-b - s)/(2*a)):
                if 0 < t < t_end: ts.append(t)
    ts.sort()
    cells = []
    prev = None
    for i in range(len(ts) - 1):
        if ts[i+1] - ts[i] < 1e-12: continue
        tm = 0.5 * (ts[i] + ts[i+1])
        ix = int(math.floor(sx + tm*dx))
        iy = int(math.floor(sy + tm*dy))
        iz = int(math.floor((a*tm + b)*tm + c))
        if 0 <= ix < 24 and 0 <= iy < 24 and 0 <= iz < 10:
            cell = (ix, iy, iz)
            if cell != prev:
                cells.append(cell)
                prev = cell
    return cells

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def sym_ring(x, y):
    # Fold into octant relative to core (11.5, 11.5)
    dx = 0 if x in (11, 12) else (11 - x if x < 11 else x - 12)
    dy = 0 if y in (11, 12) else (11 - y if y < 11 else y - 12)
    return (min(dx, dy), max(dx, dy))

rng = random.Random(123)
N = 20000
core_hits = 0
entry_counts = {}
cell_good = {}
cell_bad = {}
fire_hits = {}

for _ in range(N):
    edge = rng.randrange(4)
    p = rng.uniform(0.5, 23.5)
    if edge == 0: sx, sy = 0.0, p
    elif edge == 1: sx, sy = 24.0, p
    elif edge == 2: sx, sy = p, 0.0
    else: sx, sy = p, 24.0
    tx = 12.0 + rng.gauss(0, 1.6)
    ty = 12.0 + rng.gauss(0, 1.6)
    h = rng.uniform(3.0, 9.0)
    cells = trace_parabola(sx, sy, tx, ty, h)
    hit_idx = None
    for idx, c in enumerate(cells):
        if is_core(*c):
            hit_idx = idx
            break
    if hit_idx is not None:
        core_hits += 1
        if hit_idx > 0:
            prev = cells[hit_idx - 1]
            key = (sym_ring(prev[0], prev[1]), prev[2])
            entry_counts[key] = entry_counts.get(key, 0) + 1
        for c in cells[:hit_idx]:
            key = (sym_ring(c[0], c[1]), c[2])
            cell_good[key] = cell_good.get(key, 0) + 1
    else:
        for c in cells:
            key = (sym_ring(c[0], c[1]), c[2])
            cell_bad[key] = cell_bad.get(key, 0) + 1

print(f"Boulder core hit rate: {core_hits}/{N} = {100*core_hits/N:.2f}%")
print("\nTop entry cells immediately before hitting core ((min_d, max_d), z): count (% of core hits)")
for k, v in sorted(entry_counts.items(), key=lambda kv: -kv[1])[:15]:
    print(f"  {str(k):16s}: {v:5d} ({100*v/core_hits:5.2f}%)")

print("\nSignal-to-noise ratio (good / (good + bad)) for cells near core (z <= 5, max_d <= 4):")
rows = []
for k in set(cell_good.keys()) | set(cell_bad.keys()):
    (d1, d2), z = k
    if d2 <= 4 and z <= 5:
        g = cell_good.get(k, 0)
        b = cell_bad.get(k, 0)
        if g > 50:
            rows.append((g / (g + b), g, b, k))
for ratio, g, b, k in sorted(rows, key=lambda r: -r[0])[:25]:
    print(f"  {str(k):16s}: SNR={100*ratio:5.1f}%  good={g:5d}  bad={b:5d}")
