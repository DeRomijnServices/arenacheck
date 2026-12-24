import sim

sieges = [sim.generate_siege(5000 + i) for i in range(300)]

total_boulders = 0
core_boulders = 0
threat = [0] * 5760
waste = [0] * 5760
ram_hits = [0] * 5760
fire_hits = [0] * 5760

for siege in sieges:
    for wave_idx, (shots, rams) in enumerate(siege[:25]): # waves 1..25
        for stype, dmg, path in shots:
            if stype == 0:
                total_boulders += 1
                hits_core = (len(path) > 0 and path[-1] == -1)
                if hits_core:
                    core_boulders += 1
                    for u in path[:-1]:
                        threat[u] += 1
                else:
                    for u in path:
                        waste[u] += 1
            else:
                for u in path:
                    if u != -1:
                        fire_hits[u] += 1
        for r_dmg, path in rams:
            for u in path[:-1]:
                ram_hits[u] += 1

print(f"Waves 1..25 across 300 sieges: total_boulders={total_boulders}, core_hitting={core_boulders} ({100*core_boulders/total_boulders:.2f}%)")

# Print stats by ring r = max(|x - 11.5| - 0.5, |y - 11.5| - 0.5) (r=0 is core x,y in 11..12; r=1 is 10..13; r=2 is 9..14; r=3 is 8..15; r=4 is 7..16)
def ring_of(x, y):
    dx = max(11 - x, 0, x - 12)
    dy = max(11 - y, 0, y - 12)
    return max(dx, dy)

print("\nRing & Z summary (threat / total_boulder_hits = precision):")
for r in range(0, 7):
    line = f"r={r}: "
    for z in range(0, 8):
        th = 0
        wa = 0
        rm = 0
        cnt = 0
        for x in range(24):
            for y in range(24):
                if ring_of(x, y) == r:
                    u = sim.idx_of(x, y, z)
                    if u in sim.CORE_SET:
                        continue
                    cnt += 1
                    th += threat[u]
                    wa += waste[u]
                    rm += ram_hits[u]
        if cnt == 0:
            continue
        tot = th + wa
        prec = (100.0 * th / tot) if tot > 0 else 0.0
        if z == 0:
            line += f"z0:[th={th},wa={wa},prec={prec:.0f}%,ram={rm}] "
        else:
            line += f"z{z}:[{th}/{tot}={prec:.0f}%] "
    print(line)
