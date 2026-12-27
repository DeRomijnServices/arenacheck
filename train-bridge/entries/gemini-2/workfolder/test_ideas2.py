import json, math, subprocess
from test_ideas import run_sim, get_pos, dist

# A. Through-arch braced with WOOD web triangles to the FREE track chord!
# Wait: look at why wood web bracing between an arch above (or below!) the track and T0..T12 is magic:
# Wait: if arch is ABOVE y=0 (say y up to 10m or 12m), wood diagonals of length 8..13m buckle easily (1000/L^2 = 7t at L=12m) if pushed, UNLESS we either:
#   - Use crossed cables (X-bracing in every panel!) + rigid verticals, OR
#   - Put an intermediate chord, OR
#   - Put the arch BELOW the deck (from L2 (0,-8) up to y=-2..-3 or ABOVE up to y=+5 where L <= 5.5m!)
# WAIT A SECOND!
# What if the arch goes from L2 (0, -8) up to y = +4.5 at midspan and down to R2 (48, -8)?!
# CHECK THAT GEOMETRY!!
# At x = 0: y = -8 (L2, FIXED!).
# At x = 4 (T1): y = -4.1 -> distance to T1 (4,0) is 4.1 m!
# At x = 8 (T2): y = -0.9 -> distance to T2 (8,0) is 0.9 m!
# At x = 12 (T3): y = +1.7 -> distance to T3 (12,0) is 1.7 m!
# At x = 16 (T4): y = +3.5 -> distance to T4 (16,0) is 3.5 m!
# At x = 20 (T5): y = +4.6 -> distance to T5 (20,0) is 4.6 m!
# At x = 24 (T6): y = +5.0 -> distance to T6 (24,0) is 5.0 m!
# EVERY SINGLE VERTICAL AND DIAGONAL BETWEEN THE ARCH AND THE FREE TRACK T0..T12 IS <= 5.5 METERS LONG!!
# AND THE ARCH RISE IS STILL 5.0 - (-8.0) = 13.0 METERS!!
# AND EVERY ARCH SEGMENT IS ~4.5m LONG (FULL 200t STEEL COMPRESSION!!)!
# AND EVERY WEB MEMBER IS 1..6m WOOD (COSTS ONLY 1 COIN/M = ~80 COINS FOR THE ENTIRE WEB TRUSS!!)!

def make_crossing_truss_arch(y_top=5.0, double_ends=0):
    joints = {}
    arch = ["L2"]
    for k in range(1, 12):
        x = 4.0 * k
        u = (x - 24.0) / 24.0
        y = round(y_top - (y_top - (-8.0)) * (u * u), 1)
        if abs(y) < 0.6:
            y = -0.7 if y <= 0 else 0.7
        joints[f"A{k}"] = [x, y]
        arch.append(f"A{k}")
    arch.append("R2")

    beams = []
    # Main steel arch rib (12 segments: L2-A1, A1-A2, ..., A11-R2)
    for i in range(12):
        beams.append([arch[i], arch[i+1], "steel"])
        if i < double_ends or i >= 12 - double_ends:
            beams.append([arch[i], arch[i+1], "steel"])

    # Connect every arch joint A1..A11 vertically to T1..T11
    for k in range(1, 12):
        ya = joints[f"A{k}"][1]
        d = abs(ya)
        # If A_k is above T_k (ya > 0), T_k hangs from A_k (mostly tension -> cable or wood, wood takes both tension 40t and compression up to 40t!)
        beams.append([f"A{k}", f"T{k}", "wood"])

    # Diagonal web members in every panel!
    # Panel 0: L2-T0 and A1-T1 -> diagonal T0-A1
    beams.append(["T0", "A1", "wood"])
    beams.append(["T12", "A11", "wood"])
    for k in range(1, 11):
        # Diagonal between (Ak, Tk) and (A_{k+1}, T_{k+1})
        d1 = dist(joints, f"A{k}", f"T{k+1}")
        d2 = dist(joints, f"T{k}", f"A{k+1}")
        if d1 <= d2:
            beams.append([f"A{k}", f"T{k+1}", "wood"])
        else:
            beams.append([f"T{k}", f"A{k+1}", "wood"])

    return joints, beams

# B. Pure Cable-Stayed (trimmed under 800 coins!)
def make_cable_stayed_pure(xt=0.0, yt=16.0):
    joints = {}
    # Sub-deck rock struts to T1 and T11 directly from L1 and R1! (No extra joint needed: L1 to T1 is 5.66m!)
    # Tower from T0 to (xt, yt) in 3 segments
    for s in [1, 2, 3]:
        joints[f"PL{s}"] = [round(xt * s / 3.0, 1), round(yt * s / 3.0, 1)]
        joints[f"PR{s}"] = [round(48.0 - xt * s / 3.0, 1), round(yt * s / 3.0, 1)]
    beams = []
    # L1-T1 and R1-T11 steel struts!
    beams.append(["L1", "T1", "steel"])
    beams.append(["R1", "T11", "steel"])
    # Towers
    prevL, prevR = "T0", "T12"
    for s in [1, 2, 3]:
        curL, curR = f"PL{s}", f"PR{s}"
        beams.append([prevL, curL, "steel"])
        beams.append([prevR, curR, "steel"])
        if s < 3:
            beams.append([curL, "T1", "wood"])
            beams.append([curR, "T11", "wood"])
        prevL, prevR = curL, curR
    # Backstays to LB and RB (2 cables each = 200t)
    for _ in range(2):
        beams.append(["LB", "PL3", "cable"])
        beams.append(["RB", "PR3", "cable"])
    # Stays from PL3 to T2..T6 and PR3 to T6..T10
    for k in [2, 3, 4, 5, 6]:
        beams.append(["PL3", f"T{k}", "cable"])
        if k < 6:
            beams.append(["PR3", f"T{12-k}", "cable"])
        else:
            beams.append(["PR3", "T6", "cable"])
    return joints, beams

# C. Suspended Catenary / Inverted Arch from Towers + Sub-deck struts!
# Wait: what about a HIGH network arch where EVERY arch panel has X-braced cables + short K-truss or Warren steel/wood top chord?!
# Wait: first let's see what (A) and (B) score AND how much they cost!

for name, fn in [
    ("CrossingArch y_top=4.5", lambda: make_crossing_truss_arch(4.5, 0)),
    ("CrossingArch y_top=6.0", lambda: make_crossing_truss_arch(6.0, 0)),
    ("CrossingArch y_top=8.0", lambda: make_crossing_truss_arch(8.0, 0)),
    ("CrossingArch y_top=5.0 dbl=3", lambda: make_crossing_truss_arch(5.0, 3)),
    ("CableStayed Pure xt=0", lambda: make_cable_stayed_pure(0.0, 16.0)),
    ("CableStayed Pure xt=3", lambda: make_cable_stayed_pure(3.0, 16.0)),
]:
    j, b = fn()
    s, c, out = run_sim(j, b)
    print(f"=== {name}: score={s} t, cost={c:.1f} coins ===")
    for line in out.splitlines():
        if "At 20t" in line or "Collapsed" in line or "INVALID" in line or "beam #" in line or "TRACK" in line:
            print("  ", line)
