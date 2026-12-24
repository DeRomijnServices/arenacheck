import json, subprocess

def cost_of(t): return {"wood": 1, "stone": 3, "iron": 14}[t]

def eval_blocks(blocks_dict, order_fn=None, n=2000):
    blist = [{"x": k[0], "y": k[1], "z": k[2], "type": v} for k, v in blocks_dict.items()]
    if order_fn:
        blist.sort(key=order_fn)
    else:
        blist.sort(key=lambda b: (b["z"], abs(b["x"]-11.5) + abs(b["y"]-11.5)))
    c = sum(cost_of(b["type"]) for b in blist)
    if c > 1000:
        return c, f"OVER BUDGET ({c})"
    with open("cand.json", "w") as f:
        json.dump({"blocks": blist}, f)
    p = subprocess.run(["./sim", "cand.json", str(n)], capture_output=True, text=True)
    if p.returncode != 0:
        return c, p.stderr.strip()
    lines = p.stdout.strip().splitlines()
    return c, lines[1] + " | " + lines[2] + " | " + lines[3]

def add_ram_rings(b, rings, mat_map):
    # rings: list of Chebyshev radii from center (r=4 means x in 8..15 boundary; core is r=1: 11..12; clear zone is r=2,3: 9..14)
    # Wait: max(|x-11.5|, |y-11.5|):
    # 0.5 -> 11..12 (core)
    # 1.5 -> 10..13
    # 2.5 -> 9..14 (forbidden at z=0)
    # 3.5 -> 8..15 (first legal z=0 ring! 28 cells)
    # 4.5 -> 7..16 (36 cells)
    # ...
    for x in range(24):
        for y in range(24):
            r = int(max(abs(x - 11.5), abs(y - 11.5)) - 0.5) # r=3 is 8..15
            if r in rings and not (9 <= x <= 14 and 9 <= y <= 14):
                if (x, y, 0) not in b:
                    b[(x, y, 0)] = mat_map(x, y, r)

# Family 1: Tight core shroud + buttresses + z=0 ram rings
for shroud_mat in ["stone", "iron"]:
    for zmax in [3, 4]:
        for ram_cfg in ["3s", "4s", "6w_1s", "all_w_1s"]:
            b = {}
            # Core top 11..12, z=2..zmax+1
            for z in range(2, zmax + 2):
                for x in (11, 12):
                    for y in (11, 12):
                        b[(x, y, z)] = "stone"
            # Overhang shroud 10..13 at z=2..zmax
            for z in range(2, zmax + 1):
                for x in range(10, 14):
                    for y in range(10, 14):
                        if (x, y, z) not in b:
                            b[(x, y, z)] = shroud_mat if z == 2 else "stone"
            # z=1 face blocks around core + buttresses from r=3 (x=8/15, y=8/15)
            # Notice: for (10,11,1), buttress is (8,11,0)->(8,11,1)->(9,11,1)->(10,11,1)
            # What about corners (10,10,1)? (8,10,0)->(8,10,1)->(9,10,1)->(10,10,1)!
            for side in range(4):
                for t in range(10, 14):
                    for step, coord in [(0, 8), (1, 8), (1, 9), (1, 10)]:
                        z = 0 if step == 0 else 1
                        if side == 0: x, y = coord, t
                        elif side == 1: x, y = 23 - coord, t
                        elif side == 2: x, y = t, coord
                        else: x, y = t, 23 - coord
                        if not (z == 0 and 9 <= x <= 14 and 9 <= y <= 14) and not (11 <= x <= 12 and 11 <= y <= 12 and z <= 1):
                            b[(x, y, z)] = shroud_mat if (coord == 10 and z == 1) else "stone"
            if ram_cfg == "3s":
                add_ram_rings(b, [3, 4, 5], lambda x,y,r: "stone")
            elif ram_cfg == "4s":
                add_ram_rings(b, [3, 4, 5, 6], lambda x,y,r: "stone")
            elif ram_cfg == "6w_1s":
                add_ram_rings(b, [3, 4, 5, 6, 7, 8, 9], lambda x,y,r: "stone" if r in (3, 4) else "wood")
            elif ram_cfg == "all_w_1s":
                add_ram_rings(b, [3, 4, 5, 6, 7, 8, 9, 10], lambda x,y,r: "stone" if r in (3, 4, 5) else "wood")

            c, res = eval_blocks(b, n=1000)
            print(f"F1 shroud={shroud_mat} zmax={zmax} ram={ram_cfg} cost={c}: {res}")
