import json
import math
import random
import time
from collections import deque

COSTS = {"wood": 1, "stone": 3, "iron": 14}
HP = {"wood": 30, "stone": 80, "iron": 240}


def validate_fort(data):
    if not isinstance(data, dict) or "blocks" not in data or not isinstance(data["blocks"], list):
        return False, "Invalid top-level structure"
    seen = set()
    budget = 0
    blocks = {}
    for i, b in enumerate(data["blocks"]):
        if not isinstance(b, dict):
            return False, f"Block {i} not dict"
        if set(b.keys()) != {"x", "y", "z", "type"}:
            return False, f"Block {i} bad keys: {b.keys()}"
        x, y, z, t = b["x"], b["y"], b["z"], b["type"]
        if not (isinstance(x, int) and isinstance(y, int) and isinstance(z, int) and not isinstance(x, bool) and not isinstance(y, bool) and not isinstance(z, bool)):
            return False, f"Block {i} non-int coords"
        if not (0 <= x <= 23 and 0 <= y <= 23 and 0 <= z <= 9):
            return False, f"Block {i} outside grid: {(x,y,z)}"
        if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
            return False, f"Block {i} inside core: {(x,y,z)}"
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return False, f"Block {i} in clear ground around core: {(x,y,z)}"
        if (x, y, z) in seen:
            return False, f"Duplicate block at {(x,y,z)}"
        if t not in COSTS:
            return False, f"Unknown type {t}"
        seen.add((x, y, z))
        budget += COSTS[t]
        blocks[(x, y, z)] = t
    if budget > 1000:
        return False, f"Over budget: {budget}"

    supported = compute_supported(seen)
    if len(supported) != len(seen):
        unsup = seen - supported
        return False, f"Unsupported blocks ({len(unsup)}), e.g. {next(iter(unsup))}"
    return True, f"Valid! Blocks={len(seen)}, Cost={budget}, RepairReserve={1000 - budget}"


def compute_supported(present_set):
    dist = {}
    dq = deque()
    for pos in present_set:
        x, y, z = pos
        if z == 0 or (z == 2 and (x == 11 or x == 12) and (y == 11 or y == 12)):
            dist[pos] = 0
            dq.append(pos)
    while dq:
        pos = dq.popleft()
        d = dist[pos]
        x, y, z = pos
        up = (x, y, z + 1)
        if up in present_set and dist.get(up, 99) > d:
            dist[up] = d
            dq.appendleft(up)
        if d < 2:
            nd = d + 1
            for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                npos = (nx, ny, z)
                if npos in present_set and dist.get(npos, 99) > nd:
                    dist[npos] = nd
                    dq.append(npos)
    return set(dist.keys())


def random_edge_point(rng):
    edge = rng.randint(0, 3)
    u = rng.uniform(0.5, 23.5)
    if edge == 0:
        return 0.0, u
    elif edge == 1:
        return 24.0, u
    elif edge == 2:
        return u, 0.0
    else:
        return u, 24.0


def trace_parabola(x0, y0, tx, ty, H):
    dx = tx - x0
    dy = ty - y0
    a = 3.0 - 4.0 * H
    b = 4.0 * H - 2.5
    c = 0.5
    # Find t_end > 0 where z(t) = 0
    disc = b * b - 4.0 * a * c
    t_end = (-b - math.sqrt(disc)) / (2.0 * a)  # since a < 0, (-b - sqrt) / (2a) > 0
    ts = [0.0, t_end]
    t_apex = -b / (2.0 * a)
    if 0.0 < t_apex < t_end:
        ts.append(t_apex)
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
        d2 = b * b - 4.0 * a * (c - k)
        if d2 >= 0.0:
            sq = math.sqrt(d2)
            for t in ((-b + sq) / (2.0 * a), (-b - sq) / (2.0 * a)):
                if 0.0 < t < t_end:
                    ts.append(t)
    ts.sort()
    cells = []
    last = None
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-11:
            continue
        tm = 0.5 * (t0 + t1)
        ix = int(math.floor(x0 + tm * dx))
        iy = int(math.floor(y0 + tm * dy))
        iz = int(math.floor(c + tm * (b + tm * a)))
        if 0 <= ix < 24 and 0 <= iy < 24 and 0 <= iz < 10:
            cell = (ix, iy, iz)
            if cell != last:
                cells.append(cell)
                last = cell
    return cells


def trace_ram(x0, y0, tx, ty):
    dx = tx - x0
    dy = ty - y0
    ts = [0.0, 1.0]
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
    cells = []
    last = None
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-11:
            continue
        tm = 0.5 * (t0 + t1)
        ix = int(math.floor(x0 + tm * dx))
        iy = int(math.floor(y0 + tm * dy))
        if 0 <= ix < 24 and 0 <= iy < 24:
            cell = (ix, iy, 0)
            if cell != last:
                cells.append(cell)
                last = cell
    return cells


def generate_siege(seed):
    rng = random.Random(seed)
    waves = []
    for n in range(1, 41):
        shots = []
        for _ in range(4 + n):
            x0, y0 = random_edge_point(rng)
            tx = 12.0 + rng.gauss(0.0, 1.6)
            ty = 12.0 + rng.gauss(0.0, 1.6)
            H = rng.uniform(3.0, 9.0)
            shots.append(("boulder", 60 + 6 * n, trace_parabola(x0, y0, tx, ty, H)))
        if n % 2 == 0:
            for _ in range(n):
                x0, y0 = random_edge_point(rng)
                tx = 12.0 + rng.gauss(0.0, 2.4)
                ty = 12.0 + rng.gauss(0.0, 2.4)
                H = rng.uniform(3.0, 9.0)
                shots.append(("fire", 0, trace_parabola(x0, y0, tx, ty, H)))
        rng.shuffle(shots)
        if n % 3 == 0:
            for _ in range(2):
                x0, y0 = random_edge_point(rng)
                tx = rng.uniform(11.1, 12.9)
                ty = rng.uniform(11.1, 12.9)
                shots.append(("ram", 200 + 20 * n, trace_ram(x0, y0, tx, ty)))
        waves.append(shots)
    return waves


def is_core(cell):
    x, y, z = cell
    return (x == 11 or x == 12) and (y == 11 or y == 12) and (z == 0 or z == 1)


def simulate_siege(block_list, siege):
    # block_list: list of (x, y, z, t)
    grid_hp = {}
    grid_type = {}
    coins = 1000
    for x, y, z, t in block_list:
        pos = (x, y, z)
        grid_hp[pos] = HP[t]
        grid_type[pos] = t
        coins -= COSTS[t]
    core_hp = 100

    def drop_unsupported():
        sup = compute_supported(set(grid_hp.keys()))
        if len(sup) < len(grid_hp):
            for p in list(grid_hp.keys()):
                if p not in sup:
                    del grid_hp[p]
                    del grid_type[p]

    for wave_idx, shots in enumerate(siege):
        for kind, dmg, cells in shots:
            if kind == "fire":
                for cell in cells:
                    if is_core(cell):
                        break
                    if cell in grid_hp:
                        if grid_type[cell] == "wood":
                            # BFS up to 8 wood blocks: up, +x, -x, +y, -y, down
                            burned = [cell]
                            visited = {cell}
                            q = deque([cell])
                            while q and len(burned) < 8:
                                cx, cy, cz = q.popleft()
                                for nx, ny, nz in (
                                    (cx, cy, cz + 1),
                                    (cx + 1, cy, cz),
                                    (cx - 1, cy, cz),
                                    (cx, cy + 1, cz),
                                    (cx, cy - 1, cz),
                                    (cx, cy, cz - 1),
                                ):
                                    npos = (nx, ny, nz)
                                    if npos not in visited and grid_type.get(npos) == "wood":
                                        visited.add(npos)
                                        burned.append(npos)
                                        q.append(npos)
                                        if len(burned) == 8:
                                            break
                            for bpos in burned:
                                del grid_hp[bpos]
                                del grid_type[bpos]
                            drop_unsupported()
                        break
            else:
                rem = dmg
                for cell in cells:
                    if is_core(cell):
                        core_hp -= rem
                        break
                    if cell in grid_hp:
                        bhp = grid_hp[cell]
                        if rem >= bhp:
                            rem -= bhp
                            del grid_hp[cell]
                            del grid_type[cell]
                            drop_unsupported()
                            if rem <= 0:
                                break
                        else:
                            grid_hp[cell] = bhp - rem
                            break
                if core_hp <= 0:
                    return wave_idx
        # End of wave repair
        for x, y, z, t in block_list:
            pos = (x, y, z)
            if pos not in grid_hp:
                c = COSTS[t]
                if coins >= c:
                    if z == 0 or (z == 2 and (x == 11 or x == 12) and (y == 11 or y == 12)) or ((x, y, z - 1) in grid_hp):
                        grid_hp[pos] = HP[t]
                        grid_type[pos] = t
                        coins -= c
    return 40


if __name__ == "__main__":
    t0 = time.time()
    sieges = [generate_siege(1000 + i) for i in range(40)]
    print(f"Generated 40 sieges in {time.time() - t0:.2f}s")
