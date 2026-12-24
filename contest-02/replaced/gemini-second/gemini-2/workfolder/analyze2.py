import sim

sieges = [sim.generate_siege(5000 + i) for i in range(300)]

# Check which cells catch the boulders that hit core WITHOUT passing through CORE_TOP_SET
top_caught = 0
side_only = 0
side_threat = [0] * 5760
all_boulder_hits = [0] * 5760
fire_z0 = [0] * 13

def ring_of(x, y):
    return max(max(11 - x, 0, x - 12), max(11 - y, 0, y - 12))

for siege in sieges:
    for wave_idx, (shots, rams) in enumerate(siege[:25]):
        for stype, dmg, path in shots:
            if stype == 0:
                for u in path:
                    if u != -1:
                        all_boulder_hits[u] += 1
                if path and path[-1] == -1:
                    before = path[:-1]
                    if any(u in sim.CORE_TOP_SET for u in before):
                        top_caught += 1
                    else:
                        side_only += 1
                        for u in before:
                            side_threat[u] += 1
            else:
                for u in path:
                    if u != -1 and (u // 576) == 0:
                        rem = u % 576
                        x, y = rem // 24, rem % 24
                        fire_z0[ring_of(x, y)] += 1

print(f"Core boulders: top_caught={top_caught}, side_only={side_only} ({100*side_only/(top_caught+side_only):.2f}%)")
print("Fire hits at z=0 by ring:", {r: fire_z0[r] for r in range(13)})

print("\nWhere do side_only core boulders pass? (side_threat / all_boulder_hits):")
for r in range(0, 6):
    line = f"r={r}: "
    for z in range(0, 7):
        st = 0
        tot = 0
        for x in range(24):
            for y in range(24):
                if ring_of(x, y) == r:
                    u = sim.idx_of(x, y, z)
                    if u in sim.CORE_SET: continue
                    st += side_threat[u]
                    tot += all_boulder_hits[u]
        if st > 0 or (r >= 1 and z <= 4):
            p = 100*st/tot if tot else 0
            line += f"z{z}:[{st}/{tot}={p:.0f}%] "
    print(line)
