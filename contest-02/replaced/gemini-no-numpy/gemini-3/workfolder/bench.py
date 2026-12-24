from sim import generate_siege, simulate_siege, validate_fort, prep_blocks, is_core, COST, HP

sieges = [generate_siege(4000 + i) for i in range(100)]

# Question 1: If we block a mushroom canopy at z >= 2, what % of core-hitting boulders bypass z >= 2?
for r_canopy in (1.5, 2.5):
    canopy = set()
    for x in range(24):
        for y in range(24):
            # Support <= 2 steps from core top (11..12, 11..12, 2):
            # Manhattan distance from {11,12}x{11,12} <= 2!
            dx = max(0, 11 - x, x - 12)
            dy = max(0, 11 - y, y - 12)
            if dx + dy <= (1 if r_canopy == 1.5 else 2):
                for z in range(2, 7):
                    canopy.add((x, y, z))
    tot_cb = 0
    bypass = 0
    bypass_r35_z01 = 0
    r35_low = {(x, y, z) for x in range(8, 16) for y in range(8, 16)
               if max(abs(x - 11.5), abs(y - 11.5)) == 3.5 for z in (0, 1, 2)}
    for s in sieges:
        for w in s:
            for k, dmg, p in w:
                if k == "B" and p and is_core(*p[-1]):
                    tot_cb += 1
                    if not any(c in canopy for c in p):
                        bypass += 1
                        if not any(c in r35_low for c in p):
                            bypass_r35_z01 += 1
    print(f"Canopy (manhattan<={1 if r_canopy==1.5 else 2}, z=2..6, cols={len(canopy)//5}): "
          f"bypasses={bypass}/{tot_cb} ({100*bypass/tot_cb:.2f}%), "
          f"also bypasses r=3.5 z=0..2: {bypass_r35_z01}/{tot_cb} ({100*bypass_r35_z01/tot_cb:.2f}%)")
