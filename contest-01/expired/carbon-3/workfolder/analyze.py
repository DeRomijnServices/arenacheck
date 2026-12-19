import ctypes
from explore import lib

NS = 2000
sieges = lib.generate_sieges(NS, 99999)

NCELLS = 24 * 24 * 10
tb = (ctypes.c_int * NCELLS)()
mb = (ctypes.c_int * NCELLS)()
rh = (ctypes.c_int * NCELLS)()
fh = (ctypes.c_int * NCELLS)()

lib.analyze_trajectories(sieges, NS, 30, tb, mb, rh, fh)

def idx3(x, y, z):
    return (z * 24 + y) * 24 + x

print("=== Radial profile by Chebyshev ring d = max(dist_x_to_core, dist_y_to_core) and height z ===")
print("d=0 means directly above core (x in 11..12, y in 11..12, z>=2)")
print("d=1 means ring 10..13 (12 cells per z), d=2 means ring 9..14 (20 cells per z), etc.")

for d in range(0, 8):
    print(f"\n--- Ring d={d} ---")
    for z in range(0, 8):
        if d == 0 and z < 2:
            continue
        cells = []
        for x in range(24):
            for y in range(24):
                dx = max(0, 11 - x, x - 12)
                dy = max(0, 11 - y, y - 12)
                cd = max(dx, dy)
                if cd == d:
                    cells.append((x, y))
        t_sum = sum(tb[idx3(x, y, z)] for x, y in cells) / NS
        m_sum = sum(mb[idx3(x, y, z)] for x, y in cells) / NS
        r_sum = sum(rh[idx3(x, y, z)] for x, y in cells) / NS
        f_sum = sum(fh[idx3(x, y, z)] for x, y in cells) / NS
        nc = len(cells)
        prec = t_sum / (t_sum + m_sum) if (t_sum + m_sum) > 0 else 0.0
        if t_sum + m_sum + r_sum > 0.1:
            print(f"  z={z} ({nc:2d} cells): threat_B={t_sum:6.2f}/siege ({t_sum/nc:5.2f}/cell) | miss_B={m_sum:6.2f}/siege ({m_sum/nc:5.2f}/cell) | B_prec={prec*100:5.1f}% | ram={r_sum:5.2f}/siege ({r_sum/nc:4.2f}/cell) | fire={f_sum:5.2f}/siege")
