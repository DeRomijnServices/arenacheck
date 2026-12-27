import json, math, subprocess

def run_sim(joints, beams, fname="cand.json", verbose=False):
    rj = {k: [round(v[0], 1), round(v[1], 1)] for k, v in joints.items()}
    with open(fname, "w") as f:
        json.dump({"joints": rj, "beams": beams}, f)
    p = subprocess.run(["./sim", fname], capture_output=True, text=True)
    if verbose:
        print(p.stdout)
    score = -1
    cost = 9999.0
    for line in p.stdout.splitlines():
        if line.startswith("VALID!"):
            cost = float(line.split("Cost: ")[1].split(" ")[0])
        if line.startswith("SCORE:"):
            score = int(line.split("SCORE: ")[1].split(" ")[0])
    return score, cost, p.stdout

def get_pos(joints, nm):
    if nm in joints:
        return (round(joints[nm][0], 1), round(joints[nm][1], 1))
    fixed = {
        "L1": (0.0, -4.0), "R1": (48.0, -4.0),
        "L2": (0.0, -8.0), "R2": (48.0, -8.0),
        "LB": (-12.0, 0.0), "RB": (60.0, 0.0),
    }
    if nm in fixed: return fixed[nm]
    if nm.startswith("T"): return (int(nm[1:]) * 4.0, 0.0)
    raise KeyError(nm)

def dist(joints, a, b):
    pa, pb = get_pos(joints, a), get_pos(joints, b)
    return math.hypot(pb[0] - pa[0], pb[1] - pa[1])

# 1. Network arch with budget < 800
def make_arch(base="L2", y_base=-8.0, y_top=14.0, n_arch=11, tie_downs=True):
    rbase = {"L2": "R2", "L1": "R1", "T0": "T12"}[base]
    joints = {}
    arch = [base]
    for i in range(1, n_arch + 1):
        x = round(48.0 * i / (n_arch + 1), 1)
        u = (x - 24.0) / 24.0
        y = round(y_top - (y_top - y_base) * (u * u), 1)
        if abs(y) < 0.6 and abs((x % 4.0)) < 0.5:
            y = 0.8
        nm = f"A{i}"
        joints[nm] = [x, y]
        arch.append(nm)
    arch.append(rbase)

    beams = []
    for i in range(len(arch) - 1):
        beams.append([arch[i], arch[i+1], "steel"])

    # Hangers / diagonals between track and arch
    for k in range(1, 12):
        tk = f"T{k}"
        xk = 4.0 * k
        cands = sorted(arch[1:-1], key=lambda an: abs(get_pos(joints, an)[0] - xk))
        for an in cands[:2]:
            ya = get_pos(joints, an)[1]
            d = dist(joints, tk, an)
            if 0.5 <= d <= 30.0:
                if ya < 0.5:
                    beams.append([tk, an, "wood"])
                else:
                    beams.append([tk, an, "cable"])

    if base in ("L2", "L1"):
        for an, w in [(arch[1], "T0"), (arch[1], "L1"), (arch[-2], "T12"), (arch[-2], "R1")]:
            if an != w and 0.5 <= dist(joints, an, w) <= 30.0:
                beams.append([an, w, "wood"])

    if tie_downs:
        for k in [3, 5]:
            beams.append(["L2", f"T{k}", "cable"])
            beams.append(["R2", f"T{12-k}", "cable"])

    return joints, beams

# 2. Cable-stayed + sub-deck rock struts!
def make_cable_stayed_hybrid(xt=2.0):
    joints = {}
    joints["KL1"] = [4.0, -4.0]
    joints["KR1"] = [44.0, -4.0]

    for s in [1, 2, 3]:
        joints[f"PL{s}"] = [round(xt * s / 3.0, 1), round(16.0 * s / 3.0, 1)]
        joints[f"PR{s}"] = [round(48.0 - xt * s / 3.0, 1), round(16.0 * s / 3.0, 1)]

    beams = []
    for a, b, m in [
        ("L2", "KL1", "steel"), ("L1", "KL1", "wood"), ("KL1", "T1", "steel"), ("KL1", "T2", "wood"),
        ("R2", "KR1", "steel"), ("R1", "KR1", "wood"), ("KR1", "T11", "steel"), ("KR1", "T10", "wood"),
    ]:
        beams.append([a, b, m])

    prevL, prevR = "T0", "T12"
    for s in [1, 2, 3]:
        curL, curR = f"PL{s}", f"PR{s}"
        beams.append([prevL, curL, "steel"])
        beams.append([prevR, curR, "steel"])
        if s < 3:
            beams.append(["LB", curL, "wood" if dist(joints, "LB", curL) < 16 else "cable"])
            beams.append([curL, "T1", "wood"])
            beams.append(["RB", curR, "wood" if dist(joints, "RB", curR) < 16 else "cable"])
            beams.append([curR, "T11", "wood"])
        prevL, prevR = curL, curR

    for _ in range(2):
        beams.append(["LB", "PL3", "cable"])
        beams.append(["RB", "PR3", "cable"])

    for k in [2, 3, 4, 5, 6]:
        if dist(joints, "PL3", f"T{k}") <= 30.0:
            beams.append(["PL3", f"T{k}", "cable"])
        if dist(joints, "PR3", f"T{12-k}") <= 30.0:
            beams.append(["PR3", f"T{12-k}", "cable"])

    return joints, beams

# 3. Sub-deck pure arch (below y=0, from L2 (0,-8) -> (24, -2) -> R2 (48,-8) or (0,-8) -> (24,-12) -> inverted? No, arch curves UP toward y=-1!)
# Wait: from L2 (0,-8) up to (24, -0.8) down to R2 (48,-8), rise is 7.2 m, ALL struts to track are ultra-short (0.8m to 5m wood!!)!
def make_subdeck_arch():
    joints = {}
    arch = ["L2"]
    for k in range(1, 12):
        x = 4.0 * k
        u = (x - 24.0) / 24.0
        # Arch from -8 at ends to -1.5 at center
        y = round(-1.5 - 6.5 * (u * u), 1)
        nm = f"S{k}"
        joints[nm] = [x, y]
        arch.append(nm)
    arch.append("R2")
    beams = []
    for i in range(len(arch) - 1):
        beams.append([arch[i], arch[i+1], "steel"])
    for k in range(1, 12):
        # Vertical post from Sk to Tk (length 1.5m to 7.6m -> wood or steel!)
        d = dist(joints, f"S{k}", f"T{k}")
        beams.append([f"S{k}", f"T{k}", "wood" if d <= 5.0 else "steel"])
        # Diagonal web bracing between arch and FREE track chord!
        if k < 11:
            if k <= 5:
                beams.append([f"S{k}", f"T{k+1}", "wood"])
            else:
                beams.append([f"S{k+1}", f"T{k}", "wood"])
    beams.append(["S1", "T0", "wood"])
    beams.append(["S11", "T12", "wood"])
    return joints, beams

# 4. Leaning portal cable-stayed
def make_leaning_portal(xt=9.2):
    joints = {}
    joints["KL1"] = [4.0, -4.0]
    joints["KR1"] = [44.0, -4.0]
    for s in [1, 2, 3, 4]:
        joints[f"PL{s}"] = [round(xt * s / 4.0, 1), round(16.0 * s / 4.0, 1)]
        joints[f"PR{s}"] = [round(48.0 - xt * s / 4.0, 1), round(16.0 * s / 4.0, 1)]
    beams = []
    for a, b, m in [
        ("L2", "KL1", "steel"), ("L1", "KL1", "wood"), ("KL1", "T1", "steel"), ("KL1", "T2", "wood"),
        ("R2", "KR1", "steel"), ("R1", "KR1", "wood"), ("KR1", "T11", "steel"), ("KR1", "T10", "wood"),
    ]:
        beams.append([a, b, m])
    prevL, prevR = "T0", "T12"
    for s in [1, 2, 3, 4]:
        curL, curR = f"PL{s}", f"PR{s}"
        beams.append([prevL, curL, "steel"])
        beams.append([prevR, curR, "steel"])
        if s < 4:
            tkL = f"T{min(3, s)}"
            tkR = f"T{12 - min(3, s)}"
            beams.append([curL, tkL, "wood"])
            beams.append([curR, tkR, "wood"])
            if s <= 2:
                beams.append([curL, f"T{s-1}", "wood"])
                beams.append([curR, f"T{12-(s-1)}", "wood"])
        prevL, prevR = curL, curR
    for _ in range(2):
        beams.append(["LB", "PL4", "cable"])
        beams.append(["RB", "PR4", "cable"])
    beams.append(["PL4", "PR4", "cable"])
    for k in [2, 3, 4, 5, 6, 7]:
        if dist(joints, "PL4", f"T{k}") <= 30.0:
            beams.append(["PL4", f"T{k}", "cable"])
        if dist(joints, "PR4", f"T{12-k}") <= 30.0:
            beams.append(["PR4", f"T{12-k}", "cable"])
    return joints, beams

for name, fn in [
    ("Arch L2 y=12 n=11", lambda: make_arch("L2", -8.0, 12.0, 11, True)),
    ("Arch T0 y=15 n=10", lambda: make_arch("T0", 0.0, 15.0, 10, True)),
    ("SubDeck Arch", make_subdeck_arch),
    ("CableStayed xt=2", lambda: make_cable_stayed_hybrid(2.0)),
    ("LeaningPortal xt=9.2", lambda: make_leaning_portal(9.2)),
]:
    j, b = fn()
    s, c, out = run_sim(j, b)
    print(f"=== {name}: score={s} t, cost={c:.1f} coins ===")
    for line in out.splitlines():
        if "At 20t" in line or "Collapsed" in line or "INVALID" in line or "beam #" in line:
            print("  ", line)
