import sim
from collections import Counter

sieges = [sim.generate_siege(4000 + i) for i in range(100)]
core_set = {(x, y, z) for x in (11, 12) for y in (11, 12) for z in (0, 1)}

threat = Counter()
waste = Counter()

# Also check: if we have core tower {11,12}^2 x {2..9}, which boulders STILL hit the core without hitting the core tower first?
tower_set = {(x, y, z) for x in (11, 12) for y in (11, 12) for z in range(2, 10)}
side_threat = Counter()
total_core_boulders = 0
tower_caught = 0
side_only = 0

for s in sieges:
    for shots in s:
        for kind, dmg, cells in shots:
            if kind != "boulder":
                continue
            core_idx = None
            for idx, c in enumerate(cells):
                if c in core_set:
                    core_idx = idx
                    break
            if core_idx is not None:
                total_core_boulders += 1
                before = cells[:core_idx]
                for c in before:
                    threat[c] += 1
                if any(c in tower_set for c in before):
                    tower_caught += 1
                else:
                    side_only += 1
                    for c in before:
                        side_threat[c] += 1
            else:
                for c in cells:
                    waste[c] += 1

print(f"Total core boulders (100 sieges): {total_core_boulders}")
print(f"Caught by 2x2 core-top tower (z=2..9): {tower_caught} ({100*tower_caught/total_core_boulders:.1f}%)")
print(f"Side-entering (miss 2x2 core tower): {side_only} ({100*side_only/total_core_boulders:.1f}%)")

print("\n--- On 8..15 repairable perimeter (x in {8,15} or y in {8,15}), by (dist_along_side, z) ---")
# Group by symmetry! For cell on 8..15 perimeter:
# offset from center (11.5, 11.5): major = 3.5 (x=8 or 15), minor = |y - 11.5| in {0.5, 1.5, 2.5, 3.5}
for minor in [0.5, 1.5, 2.5, 3.5]:
    print(f"Minor offset {minor} (e.g. x=8, y={int(11.5 - minor)}):")
    for z in range(10):
        t_sum = 0
        st_sum = 0
        w_sum = 0
        cnt = 0
        for x in range(8, 16):
            for y in range(8, 16):
                if max(abs(x - 11.5), abs(y - 11.5)) == 3.5 and min(abs(x - 11.5), abs(y - 11.5)) == minor:
                    t_sum += threat[(x, y, z)]
                    st_sum += side_threat[(x, y, z)]
                    w_sum += waste[(x, y, z)]
                    cnt += 1
        tot = t_sum + w_sum
        eff = 100 * t_sum / tot if tot else 0
        seff = 100 * st_sum / tot if tot else 0
        print(f"  z={z}: side_threat={st_sum:5d}, all_threat={t_sum:5d}, waste={w_sum:5d}, precision={eff:4.1f}% (side_prec={seff:4.1f}%) [{cnt} cells]")
