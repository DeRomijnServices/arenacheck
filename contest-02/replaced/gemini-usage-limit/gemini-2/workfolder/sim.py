import json
import math
import random
from collections import deque

BLOCK_TYPES = {
    "wood": (1, 30),
    "stone": (3, 80),
    "iron": (14, 240),
}

FIRE_DIRS = [
    (0, 0, 1),   # up
    (1, 0, 0),   # +x
    (-1, 0, 0),  # -x
    (0, 1, 0),   # +y
    (0, -1, 0),  # -y
    (0, 0, -1),  # down
]

SIDE_DIRS = [
    (1, 0, 0),
    (-1, 0, 0),
    (0, 1, 0),
    (0, -1, 0),
]


def is_core(x, y, z):
    return x in (11, 12) and y in (11, 12) and z in (0, 1)


def is_top_of_core(x, y, z):
    return z == 2 and x in (11, 12) and y in (11, 12)


def check_support(standing):
    """Return set of blocks in `standing` (dict pos->hp) that remain supported."""
    dist = {}
    dq = deque()
    for pos in standing:
        x, y, z = pos
        if z == 0 or (z == 2 and x in (11, 12) and y in (11, 12)):
            dist[pos] = 0
            dq.appendleft(pos)

    while dq:
        pos = dq.popleft()
        d = dist[pos]
        x, y, z = pos
        # Straight up: cost 0
        up = (x, y, z + 1)
        if up in standing and dist.get(up, 3) > d:
            dist[up] = d
            dq.appendleft(up)
        # Sideways: cost 1
        if d < 2:
            nd = d + 1
            for dx, dy, _ in SIDE_DIRS:
                nb = (x + dx, y + dy, z)
                if nb in standing and dist.get(nb, 3) > nd:
                    dist[nb] = nd
                    dq.append(nb)

    if len(dist) == len(standing):
        return standing
    return {pos: hp for pos, hp in standing.items() if pos in dist}


def validate_fort(data):
    if not isinstance(data, dict) or "blocks" not in data:
        return False, "Missing 'blocks' key", 0
    blocks = data["blocks"]
    seen = set()
    cost = 0
    standing = {}
    for b in blocks:
        x, y, z, t = b["x"], b["y"], b["z"], b["type"]
        if not (isinstance(x, int) and isinstance(y, int) and isinstance(z, int)):
            return False, f"Non-integer coords: {b}", 0
        if not (0 <= x <= 23 and 0 <= y <= 23 and 0 <= z <= 9):
            return False, f"Outside grid: {b}", 0
        if is_core(x, y, z):
            return False, f"Inside core: {b}", 0
        if z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
            return False, f"In clear ground zone: {b}", 0
        if (x, y, z) in seen:
            return False, f"Duplicate cell: {b}", 0
        if t not in BLOCK_TYPES:
            return False, f"Unknown type: {b}", 0
        seen.add((x, y, z))
        c, hp = BLOCK_TYPES[t]
        cost += c
        standing[(x, y, z)] = hp

    if cost > 1000:
        return False, f"Over budget: {cost} > 1000", cost

    supported = check_support(standing)
    if len(supported) != len(standing):
        unsupported = set(standing.keys()) - set(supported.keys())
        return False, f"Unsupported blocks ({len(unsupported)}): e.g. {next(iter(unsupported))}", cost

    return True, "OK", cost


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


def parabola_cells(x0, y0, xt, yt, h_mid):
    """Yield (cx, cy, cz) cells along the parabola from start until hitting ground (z=0)."""
    # z(t) = a*t^2 + b*t + 0.5
    a = 3.0 - 4.0 * h_mid
    b = 4.0 * h_mid - 2.5
    c = 0.5

    # Ground hit for t > 0: a*t^2 + b*t + 0.5 = 0 (a < 0)
    disc = b * b - 2.0 * a
    t_end = (-b - math.sqrt(disc)) / (2.0 * a)

    dx = xt - x0
    dy = yt - y0

    ts = [0.0, t_end]

    # X grid planes 0..24
    if abs(dx) > 1e-12:
        inv_dx = 1.0 / dx
        for k in range(25):
            t = (k - x0) * inv_dx
            if 0.0 < t < t_end:
                ts.append(t)

    # Y grid planes 0..24
    if abs(dy) > 1e-12:
        inv_dy = 1.0 / dy
        for k in range(25):
            t = (k - y0) * inv_dy
            if 0.0 < t < t_end:
                ts.append(t)

    # Z grid planes 1..10 (z=0 is at t_end)
    two_a = 2.0 * a
    for k in range(1, 11):
        # a*t^2 + b*t + (0.5 - k) = 0
        d = b * b - 4.0 * a * (c - k)
        if d > 0.0:
            sd = math.sqrt(d)
            t1 = (-b + sd) / two_a
            t2 = (-b - sd) / two_a
            if 0.0 < t1 < t_end:
                ts.append(t1)
            if 0.0 < t2 < t_end:
                ts.append(t2)

    ts.sort()

    cells = []
    last = None
    for i in range(len(ts) - 1):
        t0_i = ts[i]
        t1_i = ts[i + 1]
        if t1_i - t0_i < 1e-12:
            continue
        tm = 0.5 * (t0_i + t1_i)
        xm = x0 + tm * dx
        ym = y0 + tm * dy
        zm = (a * tm + b) * tm + c
        cx = int(math.floor(xm))
        cy = int(math.floor(ym))
        cz = int(math.floor(zm))
        if 0 <= cx < 24 and 0 <= cy < 24 and 0 <= cz < 10:
            cell = (cx, cy, cz)
            if cell != last:
                cells.append(cell)
                last = cell
    return cells


def ram_cells(x0, y0, xt, yt):
    """Return list of (cx, cy, 0) cells along straight line from (x0, y0) to (xt, yt)."""
    dx = xt - x0
    dy = yt - y0
    ts = [0.0, 1.0]
    if abs(dx) > 1e-12:
        inv_dx = 1.0 / dx
        for k in range(25):
            t = (k - x0) * inv_dx
            if 0.0 < t < 1.0:
                ts.append(t)
    if abs(dy) > 1e-12:
        inv_dy = 1.0 / dy
        for k in range(25):
            t = (k - y0) * inv_dy
            if 0.0 < t < 1.0:
                ts.append(t)
    ts.sort()
    cells = []
    last = None
    for i in range(len(ts) - 1):
        t0_i = ts[i]
        t1_i = ts[i + 1]
        if t1_i - t0_i < 1e-12:
            continue
        tm = 0.5 * (t0_i + t1_i)
        cx = int(math.floor(x0 + tm * dx))
        cy = int(math.floor(y0 + tm * dy))
        if 0 <= cx < 24 and 0 <= cy < 24:
            cell = (cx, cy, 0)
            if cell != last:
                cells.append(cell)
                last = cell
    return cells


def generate_siege(seed):
    """Precompute all 40 waves of shots so different forts face identical precomputed trajectories."""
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
            h_mid = rng.uniform(3.0, 9.0)
            aerial.append(("boulder", b_dmg, parabola_cells(x0, y0, xt, yt, h_mid)))

        # Fire pots: every 2nd wave, n fire pots
        if n % 2 == 0:
            for _ in range(n):
                x0, y0 = random_edge_point(rng)
                xt = 12.0 + rng.gauss(0.0, 2.4)
                yt = 12.0 + rng.gauss(0.0, 2.4)
                h_mid = rng.uniform(3.0, 9.0)
                aerial.append(("fire", 0, parabola_cells(x0, y0, xt, yt, h_mid)))

        rng.shuffle(aerial)

        rams = []
        if n % 3 == 0:
            r_dmg = 200 + 20 * n
            for _ in range(2):
                x0, y0 = random_edge_point(rng)
                xt = rng.uniform(11.1, 12.9)
                yt = rng.uniform(11.1, 12.9)
                rams.append(("ram", r_dmg, ram_cells(x0, y0, xt, yt)))

        waves.append(aerial + rams)
    return waves


def simulate_siege(block_specs, waves, return_details=False):
    """
    block_specs: list of (pos, type_str, cost, full_hp)
    """
    standing = {}
    types = {}
    initial_cost = 0
    for pos, t, c, hp in block_specs:
        standing[pos] = hp
        types[pos] = t
        initial_cost += c

    coins = 1000 - initial_cost
    core_hp = 100
    fail_cause = None

    for wave_idx, shots in enumerate(waves):
        n = wave_idx + 1
        for kind, dmg, cells in shots:
            if kind == "boulder" or kind == "ram":
                rem = dmg
                for cell in cells:
                    if cell in (
                        (11, 11, 0), (11, 12, 0), (12, 11, 0), (12, 12, 0),
                        (11, 11, 1), (11, 12, 1), (12, 11, 1), (12, 12, 1),
                    ):
                        core_hp -= rem
                        if core_hp <= 0:
                            if return_details:
                                return n - 1, (kind, n, coins, len(standing))
                            return n - 1
                        break
                    if cell in standing:
                        hp = standing[cell]
                        if rem >= hp:
                            rem -= hp
                            del standing[cell]
                            standing = check_support(standing)
                            if rem == 0:
                                break
                        else:
                            standing[cell] = hp - rem
                            break
            else:  # fire
                for cell in cells:
                    if cell in (
                        (11, 11, 0), (11, 12, 0), (12, 11, 0), (12, 12, 0),
                        (11, 11, 1), (11, 12, 1), (12, 11, 1), (12, 12, 1),
                    ):
                        # Core hit: does nothing, stops
                        break
                    if cell in standing:
                        if types[cell] == "wood":
                            # BFS burn up to 8 wood blocks
                            burned = {cell}
                            q = deque([cell])
                            while q and len(burned) < 8:
                                ux, uy, uz = q.popleft()
                                for dx, dy, dz in FIRE_DIRS:
                                    nb = (ux + dx, uy + dy, uz + dz)
                                    if nb not in burned and nb in standing and types[nb] == "wood":
                                        burned.add(nb)
                                        q.append(nb)
                                        if len(burned) == 8:
                                            break
                            for bpos in burned:
                                del standing[bpos]
                            standing = check_support(standing)
                        break

        # End of wave repair walk
        if coins > 0:
            for pos, t, c, hp in block_specs:
                if pos not in standing and coins >= c:
                    x, y, z = pos
                    if z == 0 or (z == 2 and x in (11, 12) and y in (11, 12)) or ((x, y, z - 1) in standing):
                        standing[pos] = hp
                        coins -= c
                        if coins == 0:
                            break

    if return_details:
        return 40, ("survived", 40, coins, len(standing))
    return 40


def prepare_specs(data):
    specs = []
    for b in data["blocks"]:
        pos = (b["x"], b["y"], b["z"])
        t = b["type"]
        c, hp = BLOCK_TYPES[t]
        specs.append((pos, t, c, hp))
    return specs


if __name__ == "__main__":
    sieges = [generate_siege(1000 + i) for i in range(100)]
    print("Generated 100 sieges successfully.")
