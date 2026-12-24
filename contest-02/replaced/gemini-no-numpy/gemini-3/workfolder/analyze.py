from sim import generate_siege, is_core, validate_fort, simulate_siege, prep_blocks
import json

sieges = [generate_siege(2000 + i) for i in range(200)]

cell_total_b = {}
cell_core_b = {}
cell_ram = {}
total_core_b = 0
total_rams = 0

for s in sieges:
    for wave in s:
        for kind, dmg, path in wave:
            if kind == "B":
                hits_core = bool(path and is_core(*path[-1]))
                if hits_core:
                    total_core_b += 1
                for c in path:
                    if is_core(*c):
                        break
                    cell_total_b[c] = cell_total_b.get(c, 0) + 1
                    if hits_core:
                        cell_core_b[c] = cell_core_b.get(c, 0) + 1
            elif kind == "R":
                total_rams += 1
                for c in path:
                    if is_core(*c):
                        break
                    cell_ram[c] = cell_ram.get(c, 0) + 1

print(f"Total core-hitting boulders across 200 sieges: {total_core_b}")
print("Cells ranked by core-hitting boulders (showing precision = core_b / total_b):")
ranked = sorted(cell_core_b.items(), key=lambda kv: -kv[1])
# Group by symmetry class (min/max dx from 11.5, dy from 11.5, z)
sym_stats = {}
for (x, y, z), cb in cell_core_b.items():
    tb = cell_total_b[(x, y, z)]
    rm = cell_ram.get((x, y, z), 0)
    ax = abs(x - 11.5)
    ay = abs(y - 11.5)
    key = (round(min(ax, ay), 1), round(max(ax, ay), 1), z)
    if key not in sym_stats:
        sym_stats[key] = [0, 0, 0, 0, (x, y, z)]
    sym_stats[key][0] += 1
    sym_stats[key][1] += cb
    sym_stats[key][2] += tb
    sym_stats[key][3] += rm

# Count multiplicity of each symmetry class in full grid
sym_mult = {}
for x in range(24):
    for y in range(24):
        for z in range(10):
            if is_core(x, y, z):
                continue
            ax = abs(x - 11.5)
            ay = abs(y - 11.5)
            key = (round(min(ax, ay), 1), round(max(ax, ay), 1), z)
            sym_mult[key] = sym_mult.get(key, 0) + 1

print(f"{'SymClass(dmin,dmax,z)':>24} | {'Mult':>4} | {'CoreB/cell':>10} | {'TotB/cell':>9} | {'Prec%':>6} | {'Ram/cell':>8} | {'ExCell'}")
for key, (cnt, cb, tb, rm, ex) in sorted(sym_stats.items(), key=lambda kv: -kv[1][1] / sym_mult[kv[0]])[:45]:
    m = sym_mult[key]
    print(f"{str(key):>24} | {m:>4} | {cb/m:>10.1f} | {tb/m:>9.1f} | {100*cb/tb:>5.1f}% | {rm/m:>8.1f} | {ex}")

print("\nTop z=0 legal cells (outside 9..14 x 9..14) for Rams:")
for key, (cnt, cb, tb, rm, ex) in sorted(sym_stats.items(), key=lambda kv: -(kv[1][3] / sym_mult[kv[0]]) if kv[0][2] == 0 and kv[0][1] >= 3.5 else -1)[:20]:
    if key[2] != 0 or key[1] < 3.5:
        continue
    m = sym_mult[key]
    prec = 100 * cb / tb if tb else 0
    print(f"{str(key):>24} | {m:>4} | {'CoreB':>5}={cb/m:>6.1f} | {'TotB':>4}={tb/m:>6.1f} | {prec:>5.1f}% | {'Ram':>3}={rm/m:>6.1f} | {ex}")
