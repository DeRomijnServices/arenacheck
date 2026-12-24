import json, subprocess

def cost_of(t): return {"wood": 1, "stone": 3, "iron": 14}[t]

def eval_blocks(blocks_dict, order_fn=None, n=1500):
    blist = [{"x": k[0], "y": k[1], "z": k[2], "type": v} for k, v in blocks_dict.items()]
    if order_fn:
        blist.sort(key=order_fn)
    else:
        blist.sort(key=lambda b: (b["z"], max(abs(b["x"]-11.5), abs(b["y"]-11.5))))
    c = sum(cost_of(b["type"]) for b in blist)
    if c > 1000:
        return c, -1.0, f"OVER BUDGET ({c})"
    with open("cand.json", "w") as f:
        json.dump({"blocks": blist}, f)
    p = subprocess.run(["./sim", "cand.json", str(n)], capture_output=True, text=True)
    if p.returncode != 0:
        return c, -1.0, p.stderr.strip()
    lines = p.stdout.strip().splitlines()
    mean = float(lines[1].split("Mean=")[1].split()[0])
    return c, mean, lines[1] + " | " + lines[2] + " | " + lines[3]

# Test 1: Pure repairable [8..15] wall + core tower + ram rings, varying materials and upfront cost!
print("=== TEST A: Wood vs Stone vs Firebreak-Wood walls with LARGE repair banks ===")
for wall_mode in ["all_wood", "firebreak_wood", "stone_outer_wood", "all_stone", "striped_stone_wood"]:
    for wh in [5, 6, 7]:
        for ram_mode in ["s1_w4", "s2_w3", "w6_rings", "s2", "s3"]:
            b = {}
            # Core tower z=2..4
            for z in range(2, 5):
                for x in (11, 12):
                    for y in (11, 12):
                        b[(x, y, z)] = "stone" if z > 2 else "stone"
            # Perimeter [8..15] z=0..wh
            for z in range(0, wh + 1):
                for x in range(8, 16):
                    for y in range(8, 16):
                        if x in (8, 15) or y in (8, 15):
                            if wall_mode == "all_wood":
                                mat = "wood"
                            elif wall_mode == "firebreak_wood":
                                # Stone pillars every 3rd column + top cap stone so firepots hitting top hit stone, and side firepots burn <=2 wood!
                                is_fb = ((x + y) % 2 == 0 and z % 2 == 0)
                                mat = "stone" if (z == wh or (x + y) % 3 == 0) else "wood"
                            elif wall_mode == "striped_stone_wood":
                                # Alternate columns of stone and wood! Then NO wood touches another wood horizontally; vertical wood column is at most wh+1 <= 7 blocks!
                                #Even better: break vertical wood at z=3 with stone so max connected wood component is 3 blocks!
                                if (x + y) % 2 == 0 or z == 3 or z == wh:
                                    mat = "stone"
                                else:
                                    mat = "wood"
                            elif wall_mode == "stone_outer_wood":
                                mat = "stone" if z >= wh - 1 else "wood"
                            else:
                                mat = "stone"
                            b[(x, y, z)] = mat

            # Ram rings outside [8..15] at z=0
            for x in range(24):
                for y in range(24):
                    if 9 <= x <= 14 and 9 <= y <= 14: continue
                    if (x, y, 0) in b: continue
                    r = int(max(abs(x - 11.5), abs(y - 11.5)) - 0.5) # r=3 is 8..15; r=4..11 outside
                    if ram_mode == "s1_w4":
                        if r == 4: b[(x, y, 0)] = "stone"
                        elif r in (5, 6, 7, 8) and (x + y) % 1 == 0:
                            # firebreak radial lines
                            b[(x, y, 0)] = "stone" if (x == 11 or y == 11) else "wood"
                    elif ram_mode == "s2_w3":
                        if r in (4, 5): b[(x, y, 0)] = "stone"
                        elif r in (6, 7, 8): b[(x, y, 0)] = "wood"
                    elif ram_mode == "w6_rings":
                        # Concentric separated rings or radial-firebroken wood!
                        if r in (4, 5, 6, 7, 8, 9):
                            # Put stone firebreaks or air gaps? Wait: separated rings r in (4, 6, 8, 10) don't touch orthogonally except... wait, r=4 and r=6 have r=5 empty between them!
                            # Within r=4 ring, break every 4 cells with 1 stone so max wood component = 3!
                            b[(x, y, 0)] = "stone" if ((x + y) % 4 == 0) else "wood"
                    elif ram_mode == "s2":
                        if r in (4, 5): b[(x, y, 0)] = "stone"
                    elif ram_mode == "s3":
                        if r in (4, 5, 6): b[(x, y, 0)] = "stone"

            c, m, res = eval_blocks(b, n=800)
            if m >= 6.8:
                print(f"wall={wall_mode} wh={wh} ram={ram_mode} cost={c}: {res}")
