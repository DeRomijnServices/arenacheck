"""Detailed failure diagnostics in Python for 20 sample sieges to see what kills a fort."""
import json, math, random

COST = {"wood": 1, "stone": 3, "iron": 14}
MAXHP = {"wood": 30, "stone": 80, "iron": 240}

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def enforce_support(grid):
    # grid[(x,y,z)] = [type, hp]
    dist = {}
    for z in range(10):
        for (x, y, zz) in [k for k in grid if k[2] == z]:
            if z == 0 or (z == 2 and x in (11, 12) and y in (11, 12)):
                dist[(x, y, z)] = 0
            elif (x, y, z - 1) in grid:
                dist[(x, y, z)] = dist.get((x, y, z - 1), 99)
            else:
                dist[(x, y, z)] = 99
        for step in (1, 2):
            to_set = []
            for (x, y, zz) in [k for k in grid if k[2] == z]:
                if dist[(x, y, z)] <= step: continue
                for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
                    nb = (x+dx, y+dy, z)
                    if nb in grid and dist.get(nb, 99) == step - 1:
                        to_set.append((x, y, z))
                        break
            for k in to_set:
                dist[k] = step
    removed = [k for k, d in dist.items() if d > 2]
    for k in removed:
        del grid[k]
    return len(removed)

def trace(x0, y0, z0, vx, vy, a, b, t_end):
    ts = [0.0, t_end]
    if abs(vx) > 1e-12:
        for k in range(25):
            t = (k - x0) / vx
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    if abs(vy) > 1e-12:
        for k in range(25):
            t = (k - y0) / vy
            if 1e-12 < t < t_end - 1e-12: ts.append(t)
    if abs(a) > 1e-12:
        for k in range(11):
            c = z0 - k
            disc = b*b - 4*a*c
            if disc > 0:
                sd = math.sqrt(disc)
                for t in ((-b - sd)/(2*a), (-b + sd)/(2*a)):
                    if 1e-12 < t < t_end - 1e-12: ts.append(t)
    ts.sort()
    cells, prev = [], None
    for i in range(len(ts) - 1):
        if ts[i+1] - ts[i] < 1e-11: continue
        tm = 0.5 * (ts[i] + ts[i+1])
        ix = math.floor(x0 + vx * tm)
        iy = math.floor(y0 + vy * tm)
        iz = math.floor((a * tm + b) * tm + z0)
        if ix < 0 or ix >= 24 or iy < 0 or iy >= 24 or iz < 0: break
        if iz >= 10: continue
        c = (ix, iy, iz)
        if c != prev:
            cells.append(c)
            prev = c
    return cells

def inspect_fort(blocks, nruns=30):
    causes = {}
    coins_at_death = []
    core_dmg_boulder = 0
    core_dmg_ram = 0
    burned_total = 0
    collapsed_total = 0
    for seed in range(nruns):
        rng = random.Random(seed + 999)
        grid = {}
        coins = 1000
        for b in blocks:
            grid[(b["x"], b["y"], b["z"])] = [b["type"], MAXHP[b["type"]]]
            coins -= COST[b["type"]]
        core_hp = 100
        died = False
        for wave in range(1, 41):
            shots = ["B"] * (4 + wave) + (["F"] * wave if wave % 2 == 0 else [])
            rng.shuffle(shots)
            for s in shots:
                e = rng.randint(0, 3)
                u = rng.uniform(0.5, 23.5)
                x0, y0 = (0.0, u) if e==0 else (24.0, u) if e==1 else (u, 0.0) if e==2 else (u, 24.0)
                sig = 1.6 if s == "B" else 2.4
                x1, y1 = rng.gauss(12.0, sig), rng.gauss(12.0, sig)
                hm = rng.uniform(3.0, 9.0)
                a, b_ = 3.0 - 4.0*hm, 4.0*hm - 2.5
                t_end = (-b_ - math.sqrt(b_*b_ - 2.0*a)) / (2.0*a)
                cells = trace(x0, y0, 0.5, x1-x0, y1-y0, a, b_, t_end)
                if s == "B":
                    dmg = 60 + 6 * wave
                    prev_c = None
                    for c in cells:
                        if dmg <= 0: break
                        if is_core(*c):
                            core_hp -= dmg
                            core_dmg_boulder += dmg
                            if core_hp <= 0:
                                entry = "top_boulder" if (prev_c and prev_c[2] >= 2) else "side_boulder"
                                causes[entry] = causes.get(entry, 0) + 1
                                coins_at_death.append((wave - 1, coins, entry))
                                died = True
                            break
                        if c in grid:
                            if dmg < grid[c][1]:
                                grid[c][1] -= dmg
                                dmg = 0
                                break
                            else:
                                dmg -= grid[c][1]
                                del grid[c]
                                collapsed_total += enforce_support(grid)
                        prev_c = c
                else:
                    for c in cells:
                        if is_core(*c): break
                        if c in grid:
                            if grid[c][0] == "wood":
                                q = [c]
                                seen = {c}
                                idx = 0
                                while idx < len(q) and len(seen) < 8:
                                    cx, cy, cz = q[idx]; idx += 1
                                    for dx, dy, dz in ((0,0,1),(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,-1)):
                                        nb = (cx+dx, cy+dy, cz+dz)
                                        if nb in grid and grid[nb][0] == "wood" and nb not in seen:
                                            seen.add(nb); q.append(nb)
                                            if len(seen) == 8: break
                                for k in seen: del grid[k]
                                burned_total += len(seen)
                                collapsed_total += enforce_support(grid)
                            break
                if died: break
            if died: break
            if wave % 3 == 0:
                for _ in range(2):
                    e = rng.randint(0, 3)
                    u = rng.uniform(0.5, 23.5)
                    x0, y0 = (0.0, u) if e==0 else (24.0, u) if e==1 else (u, 0.0) if e==2 else (u, 24.0)
                    x1, y1 = rng.uniform(11.1, 12.9), rng.uniform(11.1, 12.9)
                    cells = trace(x0, y0, 0.5, x1-x0, y1-y0, 0.0, 0.0, 1.0)
                    dmg = 200 + 20 * wave
                    for c in cells:
                        if dmg <= 0: break
                        if is_core(*c):
                            core_hp -= dmg
                            core_dmg_ram += dmg
                            if core_hp <= 0:
                                causes["ram"] = causes.get("ram", 0) + 1
                                coins_at_death.append((wave - 1, coins, "ram"))
                                died = True
                            break
                        if c in grid:
                            if dmg < grid[c][1]:
                                grid[c][1] -= dmg; dmg = 0; break
                            else:
                                dmg -= grid[c][1]; del grid[c]
                                collapsed_total += enforce_support(grid)
                    if died: break
            if died or wave == 40: break
            # Repair
            for b in blocks:
                c = (b["x"], b["y"], b["z"])
                if c in grid: continue
                cost = COST[b["type"]]
                if coins < cost: continue
                if c[2] == 0 or (c[2] == 2 and c[0] in (11,12) and c[1] in (11,12)) or (c[0], c[1], c[2]-1) in grid:
                    grid[c] = [b["type"], MAXHP[b["type"]]]
                    coins -= cost
    print(f"Causes: {causes}")
    print(f"Core dmg from boulders: {core_dmg_boulder}, from rams: {core_dmg_ram}, burned: {burned_total}, collapsed: {collapsed_total}")
    print(f"Sample (wave_survived, coins_left, cause): {coins_at_death[:12]}")
