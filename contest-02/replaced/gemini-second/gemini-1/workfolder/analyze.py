import ctypes
import json
import time
import numpy as np

lib = ctypes.CDLL("./libsim.dylib")
lib.init_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.init_sieges.restype = None

lib.eval_fort.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.eval_fort.restype = ctypes.c_double

lib.compute_hit_heatmap.argtypes = [
    ctypes.c_int,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.compute_hit_heatmap.restype = None

t0 = time.time()
N = 2000
lib.init_sieges(N, 123456789)
print(f"Initialized {N} sieges in {time.time() - t0:.3f}s")

cb = np.zeros(24 * 24 * 10, dtype=np.int32)
mb = np.zeros(24 * 24 * 10, dtype=np.int32)
fh = np.zeros(24 * 24 * 10, dtype=np.int32)
rh = np.zeros(24 * 24 * 10, dtype=np.int32)

lib.compute_hit_heatmap(
    N, 25,
    cb.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    mb.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    fh.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
    rh.ctypes.data_as(ctypes.POINTER(ctypes.c_int)),
)

cb = cb.reshape((10, 24, 24))
mb = mb.reshape((10, 24, 24))
fh = fh.reshape((10, 24, 24))
rh = rh.reshape((10, 24, 24))

# Symmetrize by Chebyshev ring r = max(max(11-x, x-12, 0), max(11-y, y-12, 0))
# r=0 is core footprint {11,12}x{11,12}
# r=1 is 10..13 ring (12 cells)
# r=2 is 9..14 ring (20 cells) -> forbidden at z=0
# r=3 is 8..15 ring (28 cells) -> closest allowed z=0!
# r=4 is 7..16 ring (36 cells)
print("\nPer-cell average hits over 25 waves (per siege) by Chebyshev ring r and height z:")
print("r | cells |  z=0 (cb/mb/ram)  |  z=1 (cb/mb)  |  z=2 (cb/mb)  |  z=3 (cb/mb)  |  z=4 (cb/mb)  |  z=5 (cb/mb)")
for r in range(0, 12):
    cells = []
    for y in range(24):
        for x in range(24):
            dx = max(11 - x, x - 12, 0)
            dy = max(11 - y, y - 12, 0)
            if max(dx, dy) == r:
                cells.append((x, y))
    nc = len(cells)
    parts = [f"{r:2d} | {nc:5d}"]
    for z in range(6):
        c_sum = sum(cb[z, y, x] for x, y in cells) / (N * nc)
        m_sum = sum(mb[z, y, x] for x, y in cells) / (N * nc)
        if z == 0:
            r_sum = sum(rh[z, y, x] for x, y in cells) / (N * nc)
            parts.append(f"{c_sum:4.2f}/{m_sum:4.2f}/{r_sum:4.2f}")
        else:
            parts.append(f"{c_sum:4.2f}/{m_sum:4.2f}")
    print(" | ".join(parts))

print("\nAlso compare cardinal vs corner cells on r=3 (8..15 ring) at z=0:")
for tag, subset in [
    ("center-2 (11..12)", [(8, 11), (8, 12)]),
    ("mid-2 (10,13)", [(8, 10), (8, 13)]),
    ("near-corner (9,14)", [(8, 9), (8, 14)]),
    ("corner (8,8)", [(8, 8)]),
]:
    nc = len(subset)
    r_avg = sum(rh[0, y, x] for x, y in subset) / (N * nc)
    c_avg = sum(cb[0, y, x] for x, y in subset) / (N * nc)
    m_avg = sum(mb[0, y, x] for x, y in subset) / (N * nc)
    print(f"  r=3 z=0 {tag:20s}: ram={r_avg:.3f}, cb={c_avg:.3f}, mb={m_avg:.3f}")
