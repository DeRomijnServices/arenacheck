import ctypes
from explore import lib, eval_blocks, COST, TYPE_MAP

NS = 1000
sieges = lib.generate_sieges(NS, 20261219)

NCELLS = 24 * 24 * 10
tb = (ctypes.c_int * NCELLS)()
mb = (ctypes.c_int * NCELLS)()
rh = (ctypes.c_int * NCELLS)()
fh = (ctypes.c_int * NCELLS)()
lib.analyze_trajectories(sieges, NS, 30, tb, mb, rh, fh)

def idx3(x, y, z):
    return (z * 24 + y) * 24 + x

print("=== z=0 outer rings d=6..11 ===")
for d in range(6, 12):
    cells = [(x, y) for x in range(24) for y in range(24)
             if max(max(0, 11 - x, x - 12), max(0, 11 - y, y - 12)) == d]
    nc = len(cells)
    t_sum = sum(tb[idx3(x, y, 0)] for x, y in cells) / NS
    m_sum = sum(mb[idx3(x, y, 0)] for x, y in cells) / NS
    r_sum = sum(rh[idx3(x, y, 0)] for x, y in cells) / NS
    f_sum = sum(fh[idx3(x, y, 0)] for x, y in cells) / NS
    print(f"  d={d:2d} ({nc:2d} cells): threat_B={t_sum:6.2f} | miss_B={m_sum:6.2f} | ram={r_sum:5.2f} | fire={f_sum:5.2f}")

print("\n=== Precision per individual (dx, dy, z) symmetry class (0 <= dx <= dy <= 5) ===")
for d in range(0, 5):
    for dx in range(0, d + 1):
        dy = d
        cells = []
        for x in range(24):
            for y in range(24):
                cx = max(0, 11 - x, x - 12)
                cy = max(0, 11 - y, y - 12)
                if (cx == dx and cy == dy) or (cx == dy and cy == dx):
                    cells.append((x, y))
        nc = len(cells)
        row = []
        for z in range(0, 7):
            if dx == 0 and dy == 0 and z < 2:
                continue
            ts = sum(tb[idx3(x, y, z)] for x, y in cells) / NS / nc
            ms = sum(mb[idx3(x, y, z)] for x, y in cells) / NS / nc
            rs = sum(rh[idx3(x, y, z)] for x, y in cells) / NS / nc
            tot = ts + ms
            pr = (ts / tot * 100) if tot > 0 else 0
            if tot > 0.2 or rs > 0.1:
                row.append(f"z{z}:T{ts:.1f}/M{ms:.1f}({pr:.0f}%)R{rs:.1f}")
        print(f"  (dx={dx},dy={dy}) [{nc:2d}c]: " + " | ".join(row))
