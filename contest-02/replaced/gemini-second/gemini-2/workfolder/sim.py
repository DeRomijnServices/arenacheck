import json
import math
import random
import time
import sys

GX, GY, GZ = 24, 24, 10
BLOCK_COST = {"wood": 1, "stone": 3, "iron": 14}
BLOCK_HP = {"wood": 30, "stone": 80, "iron": 240}
TYPE_ID = {"wood": 1, "stone": 2, "iron": 3}
ID_COST = (0, 1, 3, 14)
ID_HP = (0, 30, 80, 240)

def idx_of(x, y, z):
    return (z * 24 + x) * 24 + y

def is_core_xyz(x, y, z):
    return (x == 11 or x == 12) and (y == 11 or y == 12) and (z == 0 or z == 1)

CORE_SET = {idx_of(x, y, z) for x in (11, 12) for y in (11, 12) for z in (0, 1)}
CORE_TOP_SET = {idx_of(x, y, 2) for x in (11, 12) for y in (11, 12)}

# Precompute neighbors for all 5760 cells
UP_IDX = [-1] * 5760
DOWN_IDX = [-1] * 5760
SIDE_NEIGH = [() for _ in range(5760)]
FIRE_NEIGH = [() for _ in range(5760)] # up, +x, -x, +y, -y, down

for z in range(GZ):
    for x in range(GX):
        for y in range(GY):
            u = idx_of(x, y, z)
            if z + 1 < GZ:
                UP_IDX[u] = idx_of(x, y, z + 1)
            if z - 1 >= 0:
                DOWN_IDX[u] = idx_of(x, y, z - 1)
            sides = []
            if x + 1 < GX: sides.append(idx_of(x + 1, y, z))
            if x - 1 >= 0: sides.append(idx_of(x - 1, y, z))
            if y + 1 < GY: sides.append(idx_of(x, y + 1, z))
            if y - 1 >= 0: sides.append(idx_of(x, y - 1, z))
            SIDE_NEIGH[u] = tuple(sides)

            fn = []
            if z + 1 < GZ: fn.append(idx_of(x, y, z + 1))
            if x + 1 < GX: fn.append(idx_of(x + 1, y, z))
            if x - 1 >= 0: fn.append(idx_of(x - 1, y, z))
            if y + 1 < GY: fn.append(idx_of(x, y + 1, z))
            if y - 1 >= 0: fn.append(idx_of(x, y - 1, z))
            if z - 1 >= 0: fn.append(idx_of(x, y, z - 1))
            FIRE_NEIGH[u] = tuple(fn)


def trace_arc(x0, y0, tx, ty, h_mid):
    a = 3.0 - 4.0 * h_mid
    b = 4.0 * h_mid - 2.5
    c = 0.5
    disc = b * b - 4.0 * a * c
    t_end = (-b - math.sqrt(disc)) / (2.0 * a)

    ts = [0.0, t_end]
    vx = tx - x0
    vy = ty - y0
    if abs(vx) > 1e-12:
        inv_vx = 1.0 / vx
        for k in range(GX + 1):
            t = (k - x0) * inv_vx
            if 1e-12 < t < t_end - 1e-12:
                ts.append(t)
    if abs(vy) > 1e-12:
        inv_vy = 1.0 / vy
        for k in range(GY + 1):
            t = (k - y0) * inv_vy
            if 1e-12 < t < t_end - 1e-12:
                ts.append(t)
    inv_2a = 0.5 / a
    for k in range(1, GZ + 1):
        d = b * b - 4.0 * a * (c - k)
        if d > 0.0:
            sd = math.sqrt(d)
            t1 = (-b + sd) * inv_2a
            t2 = (-b - sd) * inv_2a
            if 1e-12 < t1 < t_end - 1e-12:
                ts.append(t1)
            if 1e-12 < t2 < t_end - 1e-12:
                ts.append(t2)

    ts.sort()
    cells = []
    last = -2
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-11:
            continue
        tm = 0.5 * (t0 + t1)
        px = x0 + tm * vx
        py = y0 + tm * vy
        pz = (a * tm + b) * tm + c
        if px < 0.0 or px >= 24.0 or py < 0.0 or py >= 24.0 or pz < 0.0:
            if tm > 0.05:
                break
            continue
        if pz >= 10.0:
            continue
        ix = int(px)
        iy = int(py)
        iz = int(pz)
        if 0 <= ix < 24 and 0 <= iy < 24 and 0 <= iz < 10:
            u = (iz * 24 + ix) * 24 + iy
            if u in CORE_SET:
                cells.append(-1)
                break
            if u != last:
                cells.append(u)
                last = u
    return tuple(cells)


def trace_ram(x0, y0, tx, ty):
    ts = [0.0, 1.0]
    vx = tx - x0
    vy = ty - y0
    if abs(vx) > 1e-12:
        inv_vx = 1.0 / vx
        for k in range(GX + 1):
            t = (k - x0) * inv_vx
            if 1e-12 < t < 1.0 - 1e-12:
                ts.append(t)
    if abs(vy) > 1e-12:
        inv_vy = 1.0 / vy
        for k in range(GY + 1):
            t = (k - y0) * inv_vy
            if 1e-12 < t < 1.0 - 1e-12:
                ts.append(t)
    ts.sort()
    cells = []
    last = -2
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-11:
            continue
        tm = 0.5 * (t0 + t1)
        ix = int(x0 + tm * vx)
        iy = int(y0 + tm * vy)
        if ix < 0: ix = 0
        elif ix >= 24: ix = 23
        if iy < 0: iy = 0
        elif iy >= 24: iy = 23
        u = ix * 24 + iy # z = 0
        if u in CORE_SET:
            cells.append(-1)
            break
        if u != last:
            cells.append(u)
            last = u
    return tuple(cells)


def random_edge_point(rng):
    edge = rng.randrange(4)
    pos = rng.uniform(0.5, 23.5)
    if edge == 0: return 0.0, pos
    if edge == 1: return 24.0, pos
    if edge == 2: return pos, 0.0
    return pos, 24.0


def generate_siege(seed):
    rng = random.Random(seed)
    waves = []
    for wave in range(1, 41):
        nb = 4 + wave
        nf = wave if (wave % 2 == 0) else 0
        tags = [0] * nb + [1] * nf
        rng.shuffle(tags)
        b_dmg = 60 + 6 * wave
        shots = []
        for t in tags:
            x0, y0 = random_edge_point(rng)
            if t == 0:
                tx = rng.gauss(12.0, 1.6)
                ty = rng.gauss(12.0, 1.6)
                hm = rng.uniform(3.0, 9.0)
                shots.append((0, b_dmg, trace_arc(x0, y0, tx, ty, hm)))
            else:
                tx = rng.gauss(12.0, 2.4)
                ty = rng.gauss(12.0, 2.4)
                hm = rng.uniform(3.0, 9.0)
                shots.append((1, 0, trace_arc(x0, y0, tx, ty, hm)))
        rams = []
        if wave % 3 == 0:
            r_dmg = 200 + 20 * wave
            for _ in range(2):
                x0, y0 = random_edge_point(rng)
                tx = rng.uniform(11.1, 12.9)
                ty = rng.uniform(11.1, 12.9)
                rams.append((r_dmg, trace_ram(x0, y0, tx, ty)))
        waves.append((shots, rams))
    return waves


class CompiledFort:
    def __init__(self, blocks):
        # Validate and compile fort structure for ultra-fast simulation
        self.n = len(blocks)
        seen = set()
        cost = 0
        order_idx = []
        order_type = []
        order_cost = []
        order_hp = []
        order_below = [] # -2 if always supported (z=0 or core top), else cell idx of (x, y, z-1)

        by_z = [[] for _ in range(GZ)]
        for b in blocks:
            x, y, z, tp = b["x"], b["y"], b["z"], b["type"]
            if tp not in TYPE_ID:
                raise ValueError(f"Unknown type {tp}")
            if not (0 <= x < 24 and 0 <= y < 24 and 0 <= z < 10):
                raise ValueError(f"Out of bounds {(x,y,z)}")
            if is_core_xyz(x, y, z):
                raise ValueError(f"Inside core {(x,y,z)}")
            if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                raise ValueError(f"Clear ground violation {(x,y,z)}")
            u = idx_of(x, y, z)
            if u in seen:
                raise ValueError(f"Duplicate block {(x,y,z)}")
            seen.add(u)
            tid = TYPE_ID[tp]
            c = ID_COST[tid]
            h = ID_HP[tid]
            cost += c
            order_idx.append(u)
            order_type.append(tid)
            order_cost.append(c)
            order_hp.append(h)
            if z == 0 or u in CORE_TOP_SET:
                order_below.append(-2)
            else:
                order_below.append(idx_of(x, y, z - 1))
            by_z[z].append(u)

        if cost > 1000:
            raise ValueError(f"Over budget {cost} > 1000")

        self.cost = cost
        self.order_idx = tuple(order_idx)
        self.order_type = tuple(order_type)
        self.order_cost = tuple(order_cost)
        self.order_hp = tuple(order_hp)
        self.order_below = tuple(order_below)
        self.all_cells = seen

        # Precompile layer-wise support graph restricted to fort cells
        self.layers = []
        for z in range(GZ):
            layer_u = tuple(by_z[z])
            is_base = tuple((z == 0 or u in CORE_TOP_SET) for u in layer_u)
            down_u = tuple(DOWN_IDX[u] for u in layer_u)
            sides_u = tuple(tuple(v for v in SIDE_NEIGH[u] if v in seen) for u in layer_u)
            self.layers.append((layer_u, is_base, down_u, sides_u))

        # Check initial support
        grid_t = [0] * 5760
        grid_hp = [0] * 5760
        for u, tid, h in zip(self.order_idx, self.order_type, self.order_hp):
            grid_t[u] = tid
            grid_hp[u] = h
        rem = self.check_support(grid_t, grid_hp, 0)
        if rem > 0:
            raise ValueError(f"Unsupported blocks in initial design: {rem}")

    def check_support(self, grid_t, grid_hp, start_z=0):
        # Note: dist at start_z - 1 is needed if start_z > 0, so compute from z=0 (very fast: <= 400 cells!)
        dist = [99] * 5760
        removed = 0
        for z in range(GZ):
            layer_u, is_base, down_u, sides_u = self.layers[z]
            if not layer_u:
                continue
            s0 = []
            for i, u in enumerate(layer_u):
                if grid_t[u] == 0:
                    continue
                if is_base[i]:
                    dist[u] = 0
                    s0.append(i)
                else:
                    du = down_u[i]
                    d = dist[du]
                    dist[u] = d
                    if d == 0:
                        s0.append(i)
            # Relax 0 -> 1
            for i in s0:
                for v in sides_u[i]:
                    if grid_t[v] != 0 and dist[v] > 1:
                        dist[v] = 1
            # Relax 1 -> 2
            for i, u in enumerate(layer_u):
                if dist[u] == 1:
                    for v in sides_u[i]:
                        if grid_t[v] != 0 and dist[v] > 2:
                            dist[v] = 2
            # Remove > 2
            for u in layer_u:
                if grid_t[u] != 0 and dist[u] > 2:
                    grid_t[u] = 0
                    grid_hp[u] = 0
                    removed += 1
        return removed


def simulate_one(fort: CompiledFort, siege, stats=None):
    grid_t = [0] * 5760
    grid_hp = [0] * 5760
    for u, tid, h in zip(fort.order_idx, fort.order_type, fort.order_hp):
        grid_t[u] = tid
        grid_hp[u] = h

    coins = 1000 - fort.cost
    core_hp = 100
    all_cells = fort.all_cells
    check_support = fort.check_support

    for wave_idx, (shots, rams) in enumerate(siege):
        for stype, dmg_base, path in shots:
            if stype == 0:
                dmg = dmg_base
                for u in path:
                    if u == -1:
                        core_hp -= dmg
                        if stats is not None:
                            stats["b_cdmg"] += dmg
                        if core_hp <= 0:
                            if stats is not None:
                                stats["b_death"] += 1
                                stats["coins_left"] += coins
                            return wave_idx
                        break
                    if u in all_cells and grid_t[u] != 0:
                        hp_u = grid_hp[u]
                        if hp_u > dmg:
                            grid_hp[u] = hp_u - dmg
                            break
                        else:
                            dmg -= hp_u
                            grid_t[u] = 0
                            grid_hp[u] = 0
                            # Quick check if any neighbor above or side is occupied before full support scan
                            up = UP_IDX[u]
                            need_sup = (up != -1 and grid_t[up] != 0)
                            if not need_sup:
                                for sv in SIDE_NEIGH[u]:
                                    if grid_t[sv] != 0:
                                        need_sup = True
                                        break
                            if need_sup:
                                check_support(grid_t, grid_hp)
                            if dmg == 0:
                                break
            else:
                # Fire pot
                for u in path:
                    if u == -1:
                        break
                    if u in all_cells and grid_t[u] != 0:
                        if grid_t[u] == 1: # WOOD
                            q = [u]
                            grid_t[u] = 0
                            grid_hp[u] = 0
                            head = 0
                            while head < len(q):
                                cur = q[head]
                                head += 1
                                if len(q) >= 8:
                                    continue
                                for nv in FIRE_NEIGH[cur]:
                                    if grid_t[nv] == 1:
                                        grid_t[nv] = 0
                                        grid_hp[nv] = 0
                                        q.append(nv)
                                        if len(q) >= 8:
                                            break
                            check_support(grid_t, grid_hp)
                        break

        for r_dmg, path in rams:
            dmg = r_dmg
            for u in path:
                if u == -1:
                    core_hp -= dmg
                    if stats is not None:
                        stats["r_cdmg"] += dmg
                    if core_hp <= 0:
                        if stats is not None:
                            stats["r_death"] += 1
                            stats["coins_left"] += coins
                        return wave_idx
                    break
                if u in all_cells and grid_t[u] != 0:
                    hp_u = grid_hp[u]
                    if hp_u > dmg:
                        grid_hp[u] = hp_u - dmg
                        break
                    else:
                        dmg -= hp_u
                        grid_t[u] = 0
                        grid_hp[u] = 0
                        up = UP_IDX[u]
                        need_sup = (up != -1 and grid_t[up] != 0)
                        if not need_sup:
                            for sv in SIDE_NEIGH[u]:
                                if grid_t[sv] != 0:
                                    need_sup = True
                                    break
                        if need_sup:
                            check_support(grid_t, grid_hp)
                        if dmg == 0:
                            break

        # Repair walk
        if coins > 0:
            for u, tid, c, h, bel in zip(fort.order_idx, fort.order_type, fort.order_cost, fort.order_hp, fort.order_below):
                if grid_t[u] == 0 and coins >= c:
                    if bel == -2 or grid_t[bel] != 0:
                        coins -= c
                        grid_t[u] = tid
                        grid_hp[u] = h
                        if coins == 0:
                            break

    if stats is not None:
        stats["coins_left"] += coins
    return 40


def evaluate_fort(blocks, sieges):
    fort = CompiledFort(blocks)
    stats = {"b_death": 0, "r_death": 0, "coins_left": 0, "b_cdmg": 0, "r_cdmg": 0}
    scores = [simulate_one(fort, s, stats) for s in sieges]
    n = len(scores)
    mean = sum(scores) / n
    var = sum((x - mean) ** 2 for x in scores) / n
    se = math.sqrt(var / n)
    return mean, se, fort.cost, stats, scores


if __name__ == "__main__":
    t0 = time.time()
    sieges = [generate_siege(1000 + i) for i in range(200)]
    t1 = time.time()
    print(f"Generated 200 sieges in {t1 - t0:.2f}s")
    if len(sys.argv) > 1:
        with open(sys.argv[1]) as f:
            data = json.load(f)
        t2 = time.time()
        mean, se, cost, stats, _ = evaluate_fort(data["blocks"], sieges)
        t3 = time.time()
        print(f"Eval 200 sieges in {t3 - t2:.2f}s: blocks={len(data['blocks'])} cost={cost} reserve={1000-cost} mean={mean:.3f} +- {se:.3f} stats={stats}")
