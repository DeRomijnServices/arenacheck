import ctypes
from sim import lib, Simulator, BlockSpec, save_fort
from explore import sort_blocks_for_repair, default_prio
from sweep import build_fort

class DeathInfo(ctypes.Structure):
    _fields_ = [
        ("wave", ctypes.c_int),
        ("coins_left", ctypes.c_int),
        ("killed_by_ram", ctypes.c_int),
        ("prev_z", ctypes.c_int),
    ]

lib.diagnose_fort.argtypes = [
    ctypes.POINTER(BlockSpec),
    ctypes.c_int,
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(DeathInfo),
]
lib.diagnose_fort.restype = ctypes.c_double

sim = Simulator(n_sieges=400, seed=20261219)

def diagnose(blocks, label=""):
    arr, n = sim.to_c_blocks(blocks)
    err, cost = sim.validate(blocks)
    if err != 0:
        print(f"INVALID {label}: err={err} cost={cost}")
        return -1
    infos = (DeathInfo * sim.n_sieges)()
    avg = lib.diagnose_fort(arr, n, sim.ptr, sim.n_sieges, infos)
    ram_kills = sum(1 for d in infos if d.killed_by_ram == 1)
    b_z0 = sum(1 for d in infos if d.killed_by_ram == 0 and d.prev_z == 0)
    b_z1 = sum(1 for d in infos if d.killed_by_ram == 0 and d.prev_z == 1)
    b_z2 = sum(1 for d in infos if d.killed_by_ram == 0 and d.prev_z == 2)
    broke_deaths = sum(1 for d in infos if d.coins_left < 3 and d.wave < 40)
    avg_coins_left = sum(d.coins_left for d in infos) / sim.n_sieges
    print(f"{label:40s} | cost={cost:3d} rep={1000-cost:3d} | avg={avg:6.3f} | ram={ram_kills:3d} bz0={b_z0:3d} bz1={b_z1:3d} bz2={b_z2:3d} | broke={broke_deaths:3d}/400 avg_coins={avg_coins_left:5.1f}")
    return avg

# Diagnose top candidates from sweep.py + variations with MUCH MORE repair money!
candidates = [
    ("r2..6 stone (z0) + r2 z0..4", build_fort(roof_z=(2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2), ram_rings=[(3,2),(4,2),(5,2),(6,2)])),
    ("r2+r3(no corn) + moat5..8", build_fort(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2), r3_ortho={0:2,1:2,2:2,3:2,4:2}, ram_rings=[(5,2),(6,"fb"),(7,"fb"),(8,"fb")])),
    # WAIT: What if we keep cost ~350-550 so repair coins = 450-650?!
    ("r2+r3(no corn) z0..3 + r4..5 z0 stone", build_fort(roof_z=(2,2,2), r2_ortho=(2,2,2,2), r2_diag=(2,2,2), r3_ortho={0:2,1:2,2:2,3:2}, ram_rings=[(4,2),(5,2)])),
    ("r2+r3(no corn) z0..3 + r3..6 z0 fb", build_fort(roof_z=(2,2,2), r2_ortho=(2,2,2,2), r2_diag=(2,2,2), r3_ortho={0:2,1:2,2:2,3:2}, ram_rings=[(3,"fb"),(4,"fb"),(5,"fb"),(6,"fb")])),
    ("r2 stone + r3..7 z0 fb (low cost!)", build_fort(roof_z=(2,2,2,2), r2_ortho=(2,2,2,2,2), r2_diag=(2,2,2,2), ram_rings=[(3,"fb"),(4,"fb"),(5,"fb"),(6,"fb"),(7,"fb")])),
    ("r2 iron(z0,1,roof2) + r3..7 z0 fb", build_fort(roof_z=(3,2,2), r2_ortho=(3,3,2,2), r2_diag=(2,2,2), ram_rings=[(3,"fb"),(4,"fb"),(5,"fb"),(6,"fb"),(7,"fb")])),
    ("r2 3D-checker(w/s) + r3 3D-checker + fb", None),
]

for name, bd in candidates:
    if bd is None:
        # Test 3D wood-stone checkerboard!
        bd = {}
        for x in (11, 12):
            for y in (11, 12):
                for z in range(2, 6):
                    bd[(x,y,z)] = 2 if z == 2 else (1 if (x+y+z)%2==0 else 2)
        for x in range(9, 15):
            for y in range(9, 15):
                if x in (11,12) and y in (11,12): continue
                dmax = max(abs(x-11.5), abs(y-11.5))
                dmin = min(abs(x-11.5), abs(y-11.5))
                if dmax == 2.5 and dmin == 2.5: continue
                ztop = 5 if dmax == 1.5 else 4
                for z in range(0, ztop):
                    if dmax == 1.5 and dmin == 0.5 and z <= 2:
                        bd[(x,y,z)] = 2
                    else:
                        bd[(x,y,z)] = 1 if (x+y+z)%2==0 else 2
        for r in (4, 5, 6, 7):
            lo, hi = 12 - r, 11 + r
            for x in range(lo, hi+1):
                for y in range(lo, hi+1):
                    if x != lo and x != hi and y != lo and y != hi: continue
                    if (x,y,0) not in bd:
                        bd[(x,y,0)] = 1 if (x+y)%2==0 else 2
    blocks = sort_blocks_for_repair(bd, default_prio)
    diagnose(blocks, name)
