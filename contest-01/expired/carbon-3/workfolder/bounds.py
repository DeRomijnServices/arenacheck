# Compute cumulative damage per wave for:
# 1) All boulders + all rams
# 2) Only core-hitting boulders (~37% of boulders? Let's measure exact from sim!) + all rams
import ctypes
from explore import lib

NS = 1000
sieges = lib.generate_sieges(NS, 12345)

# Let's check exact fraction of boulders that hit the core in an empty world!
# In an empty world, a fort with 0 blocks dies as soon as core takes 100 dmg,
# or we can use analyze_trajectories for max_wave = 1..40!
NCELLS = 24 * 24 * 10
tb = (ctypes.c_int * NCELLS)()
mb = (ctypes.c_int * NCELLS)()
rh = (ctypes.c_int * NCELLS)()
fh = (ctypes.c_int * NCELLS)()

# Wait: analyze_trajectories counts cell-hits. Let's just compute theoretical cumulative boulder & ram damage,
# AND measure empty-world core-hitting fraction by checking d=0..1!
cum_all_b = 0
cum_ram = 0
print("Wave | All_B_dmg | Ram_dmg | Total_All | Est_CoreOnly(35%B+100%R) | Est_d1(65%B+100%R)")
for w in range(1, 26):
    bd = (4 + w) * (60 + 6 * w)
    rd = (2 * (200 + 20 * w)) if (w % 3 == 0) else 0
    cum_all_b += bd
    cum_ram += rd
    tot = cum_all_b + cum_ram
    c35 = 0.35 * cum_all_b + cum_ram
    c65 = 0.65 * cum_all_b + cum_ram
    print(f"w={w:2d} | {cum_all_b:9d} | {cum_ram:7d} | {tot:9d} | {c35:24.0f} | {c65:18.0f}")
