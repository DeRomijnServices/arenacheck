import json
import math
import random
from collections import deque

COST = {"wood": 1, "stone": 3, "iron": 14}
HP = {"wood": 30, "stone": 80, "iron": 240}
CORE_CELLS = {(x, y, z) for x in (11, 12) for y in (11, 12) for z in (0, 1)}
CORE_TOP_SUPPORT = {(x, y, 2) for x in (11, 12) for y in (11, 12)}


def is_core(x, y, z):
    return (x == 11 or x == 12) and (y == 11 or y == 12) and (z == 0 or z == 1)


def validate_fort(fort):
    if not isinstance(fort, dict) or "blocks" not in fort:
        return False, "Missing 'blocks'"
    blocks = fort["blocks"]
    if not isinstance(blocks, list):
        return False, "'blocks' must be a list"
    seen = set()
    total_cost = 0
    for b in blocks:
        x, y, z, t = b["x"], b["y"], b["z"], b["type"]
        if not (isinstance(x, int) and isinstance(y, int) and isinstance(z, int)):
            return False, f"Non-int coords: {b}"
        if not (0 <= x <= 23 and 0 <= y <= 23 and 0 <= z <= 9):
            return False, f"Outside grid: {b}"
        if is_core(x, y, z):
            return False, f"Inside core: {b}"
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return False, f"Forbidden ground around core: {b}"
        if (x, y, z) in seen:
            return False, f"Duplicate cell: {b}"
        if t not in COST:
            return False, f"Unknown type: {t}"
        seen.add((x, y, z))
        total_cost += COST[t]
    if total_cost > 1000:
        return False, f"Over budget: {total_cost}"

    supported = compute_supported(seen)
    if len(supported) != len(seen):
        unsup = seen - supported
        return False, f"Unsupported blocks ({len(unsup)}): e.g. {next(iter(unsup))}"
    return True, f"Valid! Blocks={len(blocks)}, Cost={total_cost}, RepairCoins={1000 - total_cost}"


def compute_supported(standing_cells):
    # 0-1 BFS for sideways steps <= 2
    dist = {}
    dq = deque()
    for cell in standing_cells:
        x, y, z = cell
        if z == 0 or (z == 2 and (x == 11 or x == 12) and (y == 11 or y == 12)):
            dist[cell] = 0
            dq.appendleft(cell)
    while dq:
        cell = dq.popleft()
        d = dist[cell]
        x, y, z = cell
        up = (x, y, z + 1)
        if up in standing_cells and d < dist.get(up, 99):
            dist[up] = d
            dq.appendleft(up)
        if d < 2:
            nd = d + 1
            for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                nb = (nx, ny, z)
                if nb in standing_cells and nd < dist.get(nb, 99):
                    dist[nb] = nd
                    dq.append(nb)
    return set(dist.keys())


def random_edge_point(rng):
    edge = rng.randrange(4)
    u = rng.uniform(0.5, 23.5)
    if edge == 0:
        return 0.0, u
    elif edge == 1:
        return 24.0, u
    elif edge == 2:
        return u, 0.0
    else:
        return u, 24.0


def trace_parabola(x0, y0, xt, yt, H):
    # z(t) = a t^2 + b t + c with z(0)=0.5, z(0.5)=H, z(1)=1.0
    a = 3.0 - 4.0 * H
    b = 4.0 * H - 2.5
    c = 0.5
    # End at z(t) = 0 for t > 0 (since a < 0 and c > 0, unique positive root)
    disc = b * b - 4.0 * a * c
    t_end = (-b - math.sqrt(disc)) / (2.0 * a)

    ts = [0.0, t_end]
    dx = xt - x0
    dy = yt - y0
    if abs(dx) > 1e-12:
        for k in range(25):
            t = (k - x0) / dx
            if 0.0 < t < t_end:
                ts.append(t)
    if abs(dy) > 1e-12:
        for k in range(25):
            t = (k - y0) / dy
            if 0.0 < t < t_end:
                ts.append(t)
    for k in range(1, 11):
        # a t^2 + b t + (c - k) = 0
        d = b * b - 4.0 * a * (c - k)
        if d > 0.0:
            sd = math.sqrt(d)
            t1 = (-b + sd) / (2.0 * a)
            t2 = (-b - sd) / (2.0 * a)
            if 0.0 < t1 < t_end:
                ts.append(t1)
            if 0.0 < t2 < t_end:
                ts.append(t2)
    ts.sort()
    path = []
    last = None
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-12:
            continue
        tm = 0.5 * (t0 + t1)
        xm = x0 + tm * dx
        ym = y0 + tm * dy
        zm = (a * tm + b) * tm + c
        if 0.0 <= xm < 24.0 and 0.0 <= ym < 24.0 and 0.0 <= zm < 10.0:
            ix = int(xm)
            iy = int(ym)
            iz = int(zm)
            if ix > 23: ix = 23
            if iy > 23: iy = 23
            if iz > 9: iz = 9
            cell = (ix, iy, iz)
            if cell != last:
                path.append(cell)
                last = cell
                if is_core(ix, iy, iz):
                    break
    return tuple(path)


def trace_ram(x0, y0, xt, yt):
    ts = [0.0, 1.0]
    dx = xt - x0
    dy = yt - y0
    if abs(dx) > 1e-12:
        for k in range(25):
            t = (k - x0) / dx
            if 0.0 < t < 1.0:
                ts.append(t)
    if abs(dy) > 1e-12:
        for k in range(25):
            t = (k - y0) / dy
            if 0.0 < t < 1.0:
                ts.append(t)
    ts.sort()
    path = []
    last = None
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-12:
            continue
        tm = 0.5 * (t0 + t1)
        xm = x0 + tm * dx
        ym = y0 + tm * dy
        if 0.0 <= xm < 24.0 and 0.0 <= ym < 24.0:
            ix = int(xm)
            iy = int(ym)
            if ix > 23: ix = 23
            if iy > 23: iy = 23
            cell = (ix, iy, 0)
            if cell != last:
                path.append(cell)
                last = cell
                if is_core(ix, iy, 0):
                    break
    return tuple(path)


def generate_siege(seed):
    rng = random.Random(seed)
    waves = []
    for n in range(1, 41):
        aerial = []
        # Boulders: 4 + n
        b_dmg = 60 + 6 * n
        for _ in range(4 + n):
            x0, y0 = random_edge_point(rng)
            xt = 12.0 + rng.gauss(0.0, 1.6)
            yt = 12.0 + rng.gauss(0.0, 1.6)
            H = rng.uniform(3.0, 9.0)
            aerial.append(("B", b_dmg, trace_parabola(x0, y0, xt, yt, H)))
        # Fire pots: even waves, n pots
        if n % 2 == 0:
            for _ in range(n):
                x0, y0 = random_edge_point(rng)
                xt = 12.0 + rng.gauss(0.0, 2.4)
                yt = 12.0 + rng.gauss(0.0, 2.4)
                H = rng.uniform(3.0, 9.0)
                aerial.append(("F", 0, trace_parabola(x0, y0, xt, yt, H)))
        rng.shuffle(aerial)
        shots = list(aerial)
        if n % 3 == 0:
            r_dmg = 200 + 20 * n
            for _ in range(2):
                x0, y0 = random_edge_point(rng)
                xt = rng.uniform(11.1, 12.9)
                yt = rng.uniform(11.1, 12.9)
                shots.append(("R", r_dmg, trace_ram(x0, y0, xt, yt)))
        waves.append(shots)
    return waves


FIRE_DIRS = ((0, 0, 1), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, -1))


def simulate_siege(fort_blocks, waves):
    # fort_blocks: list of (x, y, z, type_str, cost, max_hp)
    coins = 1000 - sum(b[4] for b in fort_blocks)
    hp_map = {}
    type_map = {}
    for x, y, z, t, c, mhp in fort_blocks:
        cell = (x, y, z)
        hp_map[cell] = mhp
        type_map[cell] = t

    core_hp = 100
    for wave_idx, shots in enumerate(waves):
        for kind, dmg, path in shots:
            if kind == "F":
                for cell in path:
                    if is_core(*cell):
                        break
                    if cell in hp_map:
                        if type_map[cell] == "wood":
                            # Burn BFS up to 8 wood blocks
                            burned = [cell]
                            visited = {cell}
                            q = deque([cell])
                            while q and len(burned) < 8:
                                cx, cy, cz = q.popleft()
                                for dx, dy, dz in FIRE_DIRS:
                                    nb = (cx + dx, cy + dy, cz + dz)
                                    if nb not in visited and nb in hp_map and type_map[nb] == "wood":
                                        visited.add(nb)
                                        burned.append(nb)
                                        if len(burned) == 8:
                                            break
                                        q.append(nb)
                            for bc in burned:
                                del hp_map[bc]
                                del type_map[bc]
                            # Check support once after a whole fire
                            sup = compute_supported(hp_map)
                            if len(sup) != len(hp_map):
                                for c_rem in list(hp_map.keys()):
                                    if c_rem not in sup:
                                        del hp_map[c_rem]
                                        del type_map[c_rem]
                        break
            else:
                # Boulder or Ram
                rem = dmg
                for cell in path:
                    if is_core(*cell):
                        core_hp -= rem
                        break
                    if cell in hp_map:
                        bhp = hp_map[cell]
                        if rem < bhp:
                            hp_map[cell] = bhp - rem
                            rem = 0
                            break
                        else:
                            rem -= bhp
                            del hp_map[cell]
                            del type_map[cell]
                            # Support checked after each broken block, before shot goes on
                            sup = compute_supported(hp_map)
                            if len(sup) != len(hp_map):
                                for c_rem in list(hp_map.keys()):
                                    if c_rem not in sup:
                                        del hp_map[c_rem]
                                        del type_map[c_rem]
                            if rem == 0:
                                break
            if core_hp <= 0:
                return wave_idx  # wave_idx complete waves survived (0-indexed = n-1)

        # End of wave repair walk
        for x, y, z, t, c, mhp in fort_blocks:
            cell = (x, y, z)
            if cell not in hp_map and coins >= c:
                if z == 0 or (z == 2 and (x == 11 or x == 12) and (y == 11 or y == 12)) or ((x, y, z - 1) in hp_map):
                    coins -= c
                    hp_map[cell] = mhp
                    type_map[cell] = t

    return 40


def prep_blocks(fort):
    res = []
    for b in fort["blocks"]:
        t = b["type"]
        res.append((b["x"], b["y"], b["z"], t, COST[t], HP[t]))
    return res


if __name__ == "__main__":
    import time
    t0 = time.time()
    sieges = [generate_siege(1000 + i) for i in range(100)]
    t1 = time.time()
    print(f"Generated 100 sieges in {t1 - t0:.2f}s")

    # Analyze what fraction of boulders actually hit the core if unblocked!
    total_b = 0
    hit_core_b = 0
    entry_faces = {}
    core_adjacent_hits = {}
    for s in sieges:
        for wave in s:
            for kind, dmg, path in wave:
                if kind == "B":
                    total_b += 1
                    if path and is_core(*path[-1]):
                        hit_core_b += 1
                        if len(path) >= 2:
                            prev = path[-2]
                            core_adjacent_hits[prev] = core_adjacent_hits.get(prev, 0) + 1
    print(f"Boulders hitting core if unblocked: {hit_core_b}/{total_b} = {100*hit_core_b/total_b:.2f}%")
    top_prev = sorted(core_adjacent_hits.items(), key=lambda kv: -kv[1])[:25]
    print("Top cells immediately preceding core entry for boulders:")
    for cell, cnt in top_prev:
        print(f"  {cell}: {cnt} ({100*cnt/hit_core_b:.1f}%)")
