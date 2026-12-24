import time
from sim_wrapper import lib, validate, evaluate, save_fort
from proto_sweep import dedup_blocks

lib.init_bank(1000, 424242)

def make_fort_v2(ram_rings, ram_types, dome_layers):
    """
    ram_rings: list of (r, type) where r=4 means max(|x-11.5|,|y-11.5|) == 3.5 (i.e. 8..15), r=5 means 7..16, etc.
    dome_layers: list of (x0, x1, z, type)
    """
    blocks = []
    for r, t in zip(ram_rings, ram_types):
        lo = 12 - r
        hi = 11 + r
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": t})
    for (x0, x1, z, t) in dome_layers:
        for x in range(x0, x1 + 1):
            for y in range(x0, x1 + 1):
                blocks.append({"x": x, "y": y, "z": z, "type": t})
    return dedup_blocks(blocks)

# Note: for z=1 at 9..14 to be supported, we need z=1 at ring 8..15 (r=4)!
def make_supported_dome(n_stone_ram_rings, n_iron_ram_rings, wall8_h, wall8_t, z1_9_10_t, core_z_types, cap4_z_types, cap6_z_types=None):
    blocks = []
    r_cur = 4
    for _ in range(n_iron_ram_rings):
        lo, hi = 12 - r_cur, 11 + r_cur
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": "iron"})
        r_cur += 1
    for _ in range(n_stone_ram_rings):
        lo, hi = 12 - r_cur, 11 + r_cur
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})
        r_cur += 1

    # Wall at r=4 (8..15) for z=1..wall8_h-1
    for z in range(1, wall8_h):
        for x in range(8, 16):
            for y in range(8, 16):
                if x in (8, 15) or y in (8, 15):
                    blocks.append({"x": x, "y": y, "z": z, "type": wall8_t})

    # z=1 bridge in 9..14 around core
    if z1_9_10_t:
        for x in range(9, 15):
            for y in range(9, 15):
                if x in (11, 12) and y in (11, 12):
                    continue
                blocks.append({"x": x, "y": y, "z": 1, "type": z1_9_10_t})

    # 2x2 core tower (11..12) for z=2..
    for idx, t in enumerate(core_z_types):
        z = 2 + idx
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": t})

    # 4x4 cap (10..13 minus 11..12) for z=2..
    for idx, t in enumerate(cap4_z_types):
        z = 2 + idx
        for x in range(10, 14):
            for y in range(10, 14):
                if x in (11, 12) and y in (11, 12):
                    continue
                blocks.append({"x": x, "y": y, "z": z, "type": t})

    # 6x6 cap (9..14 minus 10..13) for z=2..
    if cap6_z_types:
        for idx, t in enumerate(cap6_z_types):
            z = 2 + idx
            for x in range(9, 15):
                for y in range(9, 15):
                    if 10 <= x <= 13 and 10 <= y <= 13:
                        continue
                    blocks.append({"x": x, "y": y, "z": z, "type": t})

    return dedup_blocks(blocks)

configs = [
    ("4st_ram + w8(h3,st) + cap4(3st) + core(4st)",
     make_supported_dome(4, 0, 3, "stone", None, ["stone"]*4, ["stone"]*3)),
    ("5st_ram + w8(h3,st) + cap4(3st) + core(4st)",
     make_supported_dome(5, 0, 3, "stone", None, ["stone"]*4, ["stone"]*3)),
    ("5st_ram + w8(h2,st) + z1(st) + cap4(3st) + core(4st)",
     make_supported_dome(5, 0, 2, "stone", "stone", ["stone"]*4, ["stone"]*3)),
    ("6st_ram + w8(h2,st) + z1(st) + cap4(2st) + core(3st)",
     make_supported_dome(6, 0, 2, "stone", "stone", ["stone"]*3, ["stone"]*2)),
    ("1ir+3st_ram + w8(h2,st) + z1(st) + cap4(2st) + core(3st)",
     make_supported_dome(3, 1, 2, "stone", "stone", ["stone"]*3, ["stone"]*2)),
    ("4st_ram + w8(h4,st) + core(5st) [NO overhang]",
     make_supported_dome(4, 0, 4, "stone", None, ["stone"]*5, [])),
    ("5st_ram + w8(h4,st) + core(5st) [NO overhang]",
     make_supported_dome(5, 0, 4, "stone", None, ["stone"]*5, [])),
    ("5st_ram + w8(h3,wd/st) + z1(wd) + cap4(wd+st) + core(wd+st)",
     make_supported_dome(5, 0, 2, "stone", "wood", ["wood","wood","stone"], ["wood","stone"])),
]

best_sc = -1
best_blks = None
for name, blks in configs:
    rc, msg, cost = validate(blks)
    if rc != 0:
        print(f"{name:56s} INVALID: {msg} cost={cost}")
    else:
        sc = evaluate(blks, 1000)
        print(f"{name:56s} cost={cost:4d} res={1000-cost:4d} mean={sc:6.3f}")
        if sc > best_sc:
            best_sc = sc
            best_blks = blks
