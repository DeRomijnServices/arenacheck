import json, math, subprocess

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

def beam_cost(joints, a, b, mat):
    pm = {"wood": 1.0, "cable": 1.5, "steel": 5.0}[mat]
    return pm * dist(joints, a, b)

def eval_bridge(joints, beams, fname="cand.json"):
    rj = {k: [round(v[0], 1), round(v[1], 1)] for k, v in joints.items()}
    with open(fname, "w") as f:
        json.dump({"joints": rj, "beams": beams}, f)
    p = subprocess.run(["./sim", fname], capture_output=True, text=True)
    score = -1
    cost = 9999.0
    first_break = None
    track_broke = False
    for line in p.stdout.splitlines():
        if line.startswith("VALID!"):
            cost = float(line.split("Cost: ")[1].split(" ")[0])
        elif line.startswith("SCORE:"):
            score = int(line.split("SCORE: ")[1].split(" ")[0])
        elif "beam #" in line and first_break is None:
            first_break = int(line.split("beam #")[1].split(" ")[0])
        elif "TRACK #" in line and first_break is None:
            track_broke = True
    return score, cost, first_break, track_broke, p.stdout

def build_greedy_arch(y_top=6.5):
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
    for i in range(12):
        beams.append([arch[i], arch[i+1], "steel"])
    for k in range(1, 12):
        beams.append([f"A{k}", f"T{k}", "wood"])
    beams.append(["T0", "A1", "wood"])
    beams.append(["T12", "A11", "wood"])
    for k in range(1, 11):
        d1 = dist(joints, f"A{k}", f"T{k+1}")
        d2 = dist(joints, f"T{k}", f"A{k+1}")
        if d1 <= d2:
            beams.append([f"A{k}", f"T{k+1}", "wood"])
        else:
            beams.append([f"T{k}", f"A{k+1}", "wood"])

    # Greedy reinforcement loop: duplicate or upgrade whichever beam breaks first (symmetrically or singly!)
    while len(beams) < 148:
        score, cost, fb, tb, out = eval_bridge(joints, beams)
        if fb is None or tb:
            break
        a, b, m = beams[fb]
        # Try adding wood first if L <= 6.5, or cable if tension, or same material
        c_wood = beam_cost(joints, a, b, "wood")
        c_same = beam_cost(joints, a, b, m)
        if m == "steel":
            # Can we add a parallel wood beam (40t extra for 1/5 price!) or steel?
            # Let's check steel if budget allows, else wood!
            if cost + c_same <= 799.9:
                beams.append([a, b, "steel"])
            elif cost + c_wood <= 799.9:
                beams.append([a, b, "wood"])
            else:
                break
        else:
            if cost + c_wood <= 799.9:
                beams.append([a, b, "wood"])
            else:
                break
    score, cost, fb, tb, out = eval_bridge(joints, beams)
    return score, cost, joints, beams, out

best = (-1, None, None, None, "")
for yt in [4.5, 5.5, 6.5, 7.5, 8.5, 9.5, 10.5]:
    s, c, j, b, out = build_greedy_arch(yt)
    print(f"y_top={yt}: score={s} t, cost={c:.2f}, beams={len(b)}")
    if s > best[0]:
        best = (s, c, j, b, out)

print("\nBEST:", best[0], "cost=", best[1])
print(best[4])
rj = {k: [round(v[0], 1), round(v[1], 1)] for k, v in best[2].items()}
with open("bridge.json", "w") as f:
    json.dump({"joints": rj, "beams": best[3]}, f)
