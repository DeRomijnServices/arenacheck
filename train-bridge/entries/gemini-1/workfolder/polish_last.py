import copy, json, random, time, sim_py

t0 = time.time()
best_des = json.load(open("bridge.json"))
ev = sim_py.evaluate_design(best_des, exact=True)
best_sc, best_cost = ev["score"], ev["cost"]
print(f"Start: {best_sc} t ({best_cost:.2f})")

rng = random.Random(123)
while time.time() - t0 < 16.0:
    changed = False
    W_tgt = best_sc + 1
    det = sim_py.detail_at_weight(best_des, W_tgt)
    if not det["valid"]:
        break
    base_ov = det["overall"]

    jkeys = list(best_des["joints"].keys())
    rng.shuffle(jkeys)
    for k in jkeys:
        if time.time() - t0 >= 16.0:
            break
        ox, oy = best_des["joints"][k]
        for dx, dy in [(0.1, 0), (-0.1, 0), (0, 0.1), (0, -0.1), (0.2, 0), (-0.2, 0), (0, 0.2), (0, -0.2)]:
            nx, ny = round(ox + dx, 1), round(oy + dy, 1)
            if not (0.4 <= nx <= 47.6 and -11.9 <= ny <= -0.6):
                continue
            tdes = copy.deepcopy(best_des)
            tdes["joints"][k] = [nx, ny]
            tdet = sim_py.detail_at_weight(tdes, W_tgt)
            if tdet["valid"] and tdet["overall"] < base_ov - 1e-4:
                ex = sim_py.evaluate_design(tdes, exact=True)
                if ex["valid"] and ex["score"] >= best_sc:
                    best_des = tdes
                    base_ov = tdet["overall"]
                    if ex["score"] > best_sc or (ex["score"] == best_sc and ex["cost"] < best_cost - 0.1):
                        best_sc, best_cost = ex["score"], ex["cost"]
                        sim_py.save_design(best_des, "bridge.json")
                        print(f"[{time.time()-t0:4.1f}s] IndivCoord NEW BEST: {best_sc} t ({best_cost:.2f}) {k}->({nx},{ny})")
                        W_tgt = best_sc + 1
                        base_ov = sim_py.detail_at_weight(best_des, W_tgt)["overall"]
                    changed = True
                    break

    det = sim_py.detail_at_weight(best_des, best_sc + 1)
    if not det["valid"]:
        break
    overs = []
    for ti, tr in enumerate(det["track_ratios"]):
        if tr > 0.95:
            overs.append((tr, f"T{ti}", f"T{ti+1}", det["track_forces"][ti]))
    seen = set()
    for bi, (u, v, m) in enumerate(best_des["beams"]):
        ce = (u, v) if u < v else (v, u)
        if det["beam_ratios"][bi] > 0.95 and ce not in seen:
            seen.add(ce)
            overs.append((det["beam_ratios"][bi], u, v, det["beam_forces"][bi]))
    overs.sort(reverse=True)
    lows = sorted(range(len(best_des["beams"])), key=lambda i: det["beam_ratios"][i])

    for i1 in range(min(10, len(lows))):
        if time.time() - t0 >= 16.0 or changed:
            break
        b1 = lows[i1]
        for b2 in [None] + [lows[i2] for i2 in range(i1 + 1, min(12, len(lows)))]:
            if time.time() - t0 >= 16.0:
                break
            tdes = copy.deepcopy(best_des)
            for idx in sorted([x for x in (b1, b2) if x is not None], reverse=True):
                tdes["beams"].pop(idx)
            tev0 = sim_py.evaluate_design(tdes, exact=False)
            if tev0["valid"] and tev0["score"] >= best_sc:
                tex0 = sim_py.evaluate_design(tdes, exact=True)
                if tex0["valid"] and tex0["score"] >= best_sc and tex0["cost"] < best_cost - 0.1:
                    best_des, best_sc, best_cost = tdes, tex0["score"], tex0["cost"]
                    sim_py.save_design(best_des, "bridge.json")
                    print(f"[{time.time()-t0:4.1f}s] Trim NEW BEST: {best_sc} t ({best_cost:.2f})")
                    changed = True
                    break
            for _, u1, v1, fv1 in overs[:4]:
                for m1 in (["cable", "wood", "steel"] if fv1 > 0 else ["wood", "steel"]):
                    if len(tdes["beams"]) >= 150:
                        continue
                    c1 = copy.deepcopy(tdes)
                    c1["beams"].append([u1, v1, m1])
                    ev1 = sim_py.evaluate_design(c1, exact=False)
                    if ev1["valid"] and ev1["score"] > best_sc:
                        ex1 = sim_py.evaluate_design(c1, exact=True)
                        if ex1["valid"] and ex1["score"] > best_sc:
                            best_des, best_sc, best_cost = c1, ex1["score"], ex1["cost"]
                            sim_py.save_design(best_des, "bridge.json")
                            print(f"[{time.time()-t0:4.1f}s] Swap NEW BEST: {best_sc} t ({best_cost:.2f})")
                            changed = True
                            break
                    if len(overs) >= 2 and len(c1["beams"]) < 150:
                        _, u2, v2, fv2 = overs[1]
                        for m2 in (["cable", "wood"] if fv2 > 0 else ["wood"]):
                            c2 = copy.deepcopy(c1)
                            c2["beams"].append([u2, v2, m2])
                            ev2 = sim_py.evaluate_design(c2, exact=False)
                            if ev2["valid"] and ev2["score"] > best_sc:
                                ex2 = sim_py.evaluate_design(c2, exact=True)
                                if ex2["valid"] and ex2["score"] > best_sc:
                                    best_des, best_sc, best_cost = c2, ex2["score"], ex2["cost"]
                                    sim_py.save_design(best_des, "bridge.json")
                                    print(f"[{time.time()-t0:4.1f}s] Swap2x2 NEW BEST: {best_sc} t ({best_cost:.2f})")
                                    changed = True
                                    break
                        if changed:
                            break
                if changed:
                    break
            if changed:
                break
    if not changed:
        break

sim_py.save_design(best_des, "bridge.json")
print(f"Final polished: {best_sc} t ({best_cost:.2f})")
