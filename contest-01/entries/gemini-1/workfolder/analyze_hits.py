import ctypes, math
import sim_py

# Let's inspect hit statistics directly using Python on 2000 sieges or C helper!
# Actually let's write a small C analyzer or Python ray stats over 2000 waves.
import random

def trace_parabola(x0, y0, xt, yt, hm, is_ram=False):
    dx, dy = xt - x0, yt - y0
    c = 0.5
    s_end = 100.0
    if not is_ram:
        a = 3.0 - 4.0 * hm
        b = 4.0 * hm - 2.5
        disc = b*b - 4*a*c
        s_end = (-b - math.sqrt(disc)) / (2*a)
    else:
        a = b = 0.0
    ts = [0.0, s_end]
    if abs(dx) > 1e-12:
        for k in range(25):
            s = (k - x0) / dx
            if 1e-11 < s < s_end: ts.append(s)
    if abs(dy) > 1e-12:
        for k in range(25):
            s = (k - y0) / dy
            if 1e-11 < s < s_end: ts.append(s)
    if not is_ram:
        for k in range(1, 11):
            disc = b*b - 4*a*(c - k)
            if disc > 0:
                sq = math.sqrt(disc)
                for s in ((-b + sq)/(2*a), (-b - sq)/(2*a)):
                    if 1e-11 < s < s_end: ts.append(s)
    ts.sort()
    cells = []
    prev = None
    for i in range(len(ts) - 1):
        if ts[i+1] - ts[i] < 1e-11: continue
        sm = 0.5 * (ts[i] + ts[i+1])
        xm, ym = x0 + sm*dx, y0 + sm*dy
        zm = 0.5 if is_ram else (a*sm*sm + b*sm + c)
        if xm < 0 or xm >= 24 or ym < 0 or ym >= 24:
            if sm > 1e-9: break
            continue
        if zm < 0: break
        if zm >= 10: continue
        cell = (int(xm), int(ym), int(zm))
        if cell != prev:
            cells.append(cell)
            prev = cell
    return cells

def is_core(c):
    return c[0] in (11, 12) and c[1] in (11, 12) and c[2] in (0, 1)

def ring_dist(x, y):
    # Chebyshev distance from core {11,12}x{11,12}: ring 1 is 10..13, ring 2 is 9..14, ..., ring 11 is 0..23
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return max(dx, dy)

rng = random.Random(42)
N = 20000
b_core = 0
ring_z_b_core = {}
ring_z_b_miss = {}
ring_z_fp = {}

for _ in range(N):
    edge = rng.randrange(4)
    p = rng.uniform(0.5, 23.5)
    x0, y0 = [(0.0, p), (24.0, p), (p, 0.0), (p, 24.0)][edge]
    xt, yt = 12.0 + rng.gauss(0, 1.6), 12.0 + rng.gauss(0, 1.6)
    hm = rng.uniform(3.0, 9.0)
    path = trace_parabola(x0, y0, xt, yt, hm, False)
    hits_core = any(is_core(c) for c in path)
    if hits_core:
        b_core += 1
    seen = set()
    for c in path:
        if is_core(c): break
        rz = (ring_dist(c[0], c[1]), c[2])
        if rz not in seen:
            seen.add(rz)
            if hits_core:
                ring_z_b_core[rz] = ring_z_b_core.get(rz, 0) + 1
            else:
                ring_z_b_miss[rz] = ring_z_b_miss.get(rz, 0) + 1

for _ in range(N):
    edge = rng.randrange(4)
    p = rng.uniform(0.5, 23.5)
    x0, y0 = [(0.0, p), (24.0, p), (p, 0.0), (p, 24.0)][edge]
    xt, yt = 12.0 + rng.gauss(0, 2.4), 12.0 + rng.gauss(0, 2.4)
    hm = rng.uniform(3.0, 9.0)
    path = trace_parabola(x0, y0, xt, yt, hm, False)
    seen = set()
    for c in path:
        if is_core(c): break
        rz = (ring_dist(c[0], c[1]), c[2])
        if rz not in seen:
            seen.add(rz)
            ring_z_fp[rz] = ring_z_fp.get(rz, 0) + 1

print(f"Fraction of boulders that hit unobstructed core: {b_core/N:.4f}")
print("\nRing r, z=0..5: (core_boulder%, miss_boulder%, firepot%)")
for r in range(1, 12):
    row = []
    for z in range(6):
        cb = 100.0 * ring_z_b_core.get((r, z), 0) / N
        mb = 100.0 * ring_z_b_miss.get((r, z), 0) / N
        fp = 100.0 * ring_z_fp.get((r, z), 0) / N
        row.append(f"z{z}:{cb:4.1f}/{mb:4.1f}/{fp:4.1f}")
    print(f"r={r:2d} | " + " | ".join(row))
