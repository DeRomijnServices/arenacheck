import math, random, json

# Pure python diagnostic simulator on 20 sieges to print exact cause of death, coins remaining, core damage by wave!
COST = {"wood": 1, "stone": 3, "iron": 14}
STRENGTH = {"wood": 30, "stone": 80, "iron": 240}

def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)

def enforce_support(grid):
    # grid: dict (x,y,z) -> [hp, type]
    dist = {}
    q0 = []
    for (x, y, z) in list(grid.keys()):
        if z == 0 or (x in (11, 12) and y in (11, 12) and z == 2):
            if (x, y, z) not in dist:
                dist[(x, y, z)] = 0
                q0.append((x, y, z))
                uz = z + 1
                while (x, y, uz) in grid:
                    if (x, y, uz) not in dist:
                        dist[(x, y, uz)] = 0
                        q0.append((x, y, uz))
                    uz += 1
    q1 = []
    for (x, y, z) in q0:
        for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
            nx, ny = x + dx, y + dy
            if (nx, ny, z) in grid and dist.get((nx, ny, z), 99) > 1:
                dist[(nx, ny, z)] = 1
                q1.append((nx, ny, z))
                uz = z + 1
                while (nx, ny, uz) in grid:
                    if dist.get((nx, ny, uz), 99) > 1:
                        dist[(nx, ny, uz)] = 1
                        q1.append((nx, ny, uz))
                    uz += 1
    for (x, y, z) in q1:
        for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
            nx, ny = x + dx, y + dy
            if (nx, ny, z) in grid and dist.get((nx, ny, z), 99) > 2:
                dist[(nx, ny, z)] = 2
                uz = z + 1
                while (nx, ny, uz) in grid:
                    if dist.get((nx, ny, uz), 99) > 2:
                        dist[(nx, ny, uz)] = 2
                    uz += 1
    collapsed = 0
    for k in list(grid.keys()):
        if dist.get(k, 99) > 2:
            del grid[k]
            collapsed += 1
    return collapsed

def trace_cells(kind, x0, y0, xt, yt, h_mid):
    dx, dy = xt - x0, yt - y0
    if kind == 2:
        ts = [0.0, 1.0]
        if abs(dx) > 1e-12:
            ts += [(k - x0)/dx for k in range(25) if 0 < (k - x0)/dx < 1]
        if abs(dy) > 1e-12:
            ts += [(k - y0)/dy for k in range(25) if 0 < (k - y0)/dy < 1]
        ts.sort()
        cells = []
        prev = None
        for i in range(len(ts)-1):
            if ts[i+1] - ts[i] <= 1e-13: continue
            tm = 0.5*(ts[i]+ts[i+1])
            xm, ym = x0 + tm*dx, y0 + tm*dy
            if not (0 <= xm < 24 and 0 <= ym < 24): break
            c = (int(math.floor(xm)), int(math.floor(ym)), 0)
            if c != prev:
                cells.append(c)
                prev = c
        return cells
    a = 3.0 - 4.0 * h_mid
    b = 4.0 * h_mid - 2.5
    c = 0.5
    t_end = (-b - math.sqrt(b*b - 4*a*c)) / (2*a)
    ts = [0.0, t_end]
    if abs(dx) > 1e-12:
        ts += [(k - x0)/dx for k in range(25) if 0 < (k - x0)/dx < t_end]
    if abs(dy) > 1e-12:
        ts += [(k - y0)/dy for k in range(25) if 0 < (k - y0)/dy < t_end]
    for k in range(1, 11):
        disc = b*b - 4*a*(c - k)
        if disc > 0:
            sd = math.sqrt(disc)
            for r in ((-b+sd)/(2*a), (-b-sd)/(2*a)):
                if 0 < r < t_end: ts.append(r)
    ts.sort()
    cells = []
    prev = None
    for i in range(len(ts)-1):
        if ts[i+1] - ts[i] <= 1e-13: continue
        tm = 0.5*(ts[i]+ts[i+1])
        xm, ym = x0 + tm*dx, y0 + tm*dy
        if not (0 <= xm < 24 and 0 <= ym < 24): break
        zm = (a*tm + b)*tm + c
        if zm < 0: break
        if zm >= 10:
            prev = None
            continue
        cell = (int(math.floor(xm)), int(math.floor(ym)), int(math.floor(zm)))
        if cell != prev:
            cells.append(cell)
            prev = cell
    return cells

def diagnose(blocks, n_sieges=30):
    init_cost = sum(COST[b["type"]] for b in blocks)
    causes = {"boulder": 0, "ram": 0}
    boulder_leak_wave = {}
    ram_leak_wave = {}
    coins_at_death = []
    burned_total = 0
    collapsed_total = 0
    waves = []

    for seed in range(n_sieges):
        rng = random.Random(1000 + seed)
        grid = {(b["x"], b["y"], b["z"]): [STRENGTH[b["type"]], b["type"]] for b in blocks}
        coins = 1000 - init_cost
        core_hp = 100
        survived = 40
        for n in range(1, 41):
            shots = []
            for _ in range(4 + n):
                e = rng.randrange(4); p = rng.uniform(0.5, 23.5)
                x0, y0 = [(0.0,p),(24.0,p),(p,0.0),(p,24.0)][e]
                shots.append((0, x0, y0, 12+rng.gauss(0,1.6), 12+rng.gauss(0,1.6), rng.uniform(3,9), 60+6*n))
            if n % 2 == 0:
                for _ in range(n):
                    e = rng.randrange(4); p = rng.uniform(0.5, 23.5)
                    x0, y0 = [(0.0,p),(24.0,p),(p,0.0),(p,24.0)][e]
                    shots.append((1, x0, y0, 12+rng.gauss(0,2.4), 12+rng.gauss(0,2.4), rng.uniform(3,9), 0))
            rng.shuffle(shots)
            if n % 3 == 0:
                for _ in range(2):
                    e = rng.randrange(4); p = rng.uniform(0.5, 23.5)
                    x0, y0 = [(0.0,p),(24.0,p),(p,0.0),(p,24.0)][e]
                    shots.append((2, x0, y0, rng.uniform(11.1,12.9), rng.uniform(11.1,12.9), 0, 200+20*n))
            died = False
            for kind, x0, y0, xt, yt, hm, dmg in shots:
                cells = trace_cells(kind, x0, y0, xt, yt, hm)
                rem = dmg
                for c in cells:
                    if is_core(*c):
                        if kind == 0:
                            core_hp -= rem
                            boulder_leak_wave[n] = boulder_leak_wave.get(n, 0) + rem
                            if core_hp <= 0: causes["boulder"] += 1
                        elif kind == 2:
                            core_hp -= rem
                            ram_leak_wave[n] = ram_leak_wave.get(n, 0) + rem
                            if core_hp <= 0: causes["ram"] += 1
                        break
                    if c in grid:
                        if kind == 1:
                            if grid[c][1] == "wood":
                                q = [c]
                                del grid[c]
                                head = 0
                                while head < len(q) and len(q) < 8:
                                    cx, cy, cz = q[head]; head += 1
                                    for dx, dy, dz in ((0,0,1),(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,-1)):
                                        nc = (cx+dx, cy+dy, cz+dz)
                                        if nc in grid and grid[nc][1] == "wood":
                                            del grid[nc]
                                            q.append(nc)
                                            if len(q) == 8: break
                                burned_total += len(q)
                                collapsed_total += enforce_support(grid)
                            break
                        else:
                            if grid[c][0] > rem:
                                grid[c][0] -= rem
                                break
                            else:
                                rem -= grid[c][0]
                                del grid[c]
                                collapsed_total += enforce_support(grid)
                                if rem <= 0: break
                if core_hp <= 0:
                    survived = n - 1
                    coins_at_death.append(coins)
                    died = True
                    break
            if died:
                break
            if n < 40 and coins > 0:
                for b in blocks:
                    c = (b["x"], b["y"], b["z"])
                    if c in grid: continue
                    cost = COST[b["type"]]
                    if coins < cost: continue
                    z = b["z"]
                    if z == 0 or (b["x"] in (11,12) and b["y"] in (11,12) and z == 2) or (b["x"], b["y"], z-1) in grid:
                        coins -= cost
                        grid[c] = [STRENGTH[b["type"]], b["type"]]
        waves.append(survived)
    print(f"Avg waves: {sum(waves)/len(waves):.2f}, init_cost={init_cost}, death_causes={causes}, avg_coins_left={sum(coins_at_death)/max(1,len(coins_at_death)):.1f}")
    print(f"Burned/siege={burned_total/n_sieges:.1f}, Collapsed/siege={collapsed_total/n_sieges:.1f}")
    print("Boulder leak by wave:", sorted(boulder_leak_wave.items())[:10])
    print("Ram leak by wave:", sorted(ram_leak_wave.items())[:10])

if __name__ == "__main__":
    data = json.load(open("fort.json"))
    diagnose(data["blocks"])
