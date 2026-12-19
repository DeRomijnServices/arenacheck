"""Exact local validator and fast precomputed-trajectory siege simulator."""
import json
import math
import random
from collections import deque

COSTS = {"wood": 1, "stone": 3, "iron": 14}
STRENGTHS = {"wood": 30, "stone": 80, "iron": 240}
BUDGET = 1000
MAX_WAVES = 40

def is_core(x, y, z):
    return (x == 11 or x == 12) and (y == 11 or y == 12) and (z == 0 or z == 1)

def cell_idx(x, y, z):
    return (z * 24 + y) * 24 + x

def idx_to_xyz(idx):
    z, rem = divmod(idx, 576)
    y, x = divmod(rem, 24)
    return x, y, z

# Precompute neighbors and support base flags for all 5760 cells
N_CELLS = 24 * 24 * 10
UP_NB = [-1] * N_CELLS
SIDE_NBS = [[] for _ in range(N_CELLS)]
FIRE_NBS = [[] for _ in range(N_CELLS)]
IS_CORE = [False] * N_CELLS
IS_BASE_SUPPORT = [False] * N_CELLS
BELOW_IDX = [-1] * N_CELLS  # -2 for ground/core-top, else cell_idx(x, y, z-1)

for z in range(10):
    for y in range(24):
        for x in range(24):
            idx = cell_idx(x, y, z)
            if is_core(x, y, z):
                IS_CORE[idx] = True
            if z == 0 or (z == 2 and (x == 11 or x == 12) and (y == 11 or y == 12)):
                IS_BASE_SUPPORT[idx] = True
                BELOW_IDX[idx] = -2
            else:
                BELOW_IDX[idx] = cell_idx(x, y, z - 1)
            if z + 1 < 10:
                UP_NB[idx] = cell_idx(x, y, z + 1)
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < 24 and 0 <= ny < 24:
                    SIDE_NBS[idx].append(cell_idx(nx, ny, z))
            # Fire order: up, +x, -x, +y, -y, down
            for dx, dy, dz in ((0, 0, 1), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, -1)):
                nx, ny, nz = x + dx, y + dy, z + dz
                if 0 <= nx < 24 and 0 <= ny < 24 and 0 <= nz < 10:
                    FIRE_NBS[idx].append(cell_idx(nx, ny, nz))


def compute_supported_indices(present_set):
    """Return set of block indices in present_set that have valid support (<=2 sideways steps)."""
    dist = {}
    dq = deque()
    for idx in present_set:
        if IS_BASE_SUPPORT[idx]:
            dist[idx] = 0
            dq.append(idx)
    while dq:
        u = dq.popleft()
        du = dist[u]
        up = UP_NB[u]
        if up != -1 and up in present_set:
            if up not in dist or du < dist[up]:
                dist[up] = du
                dq.appendleft(up)
        if du < 2:
            nd = du + 1
            for v in SIDE_NBS[u]:
                if v in present_set and (v not in dist or nd < dist[v]):
                    dist[v] = nd
                    dq.append(v)
    return set(dist.keys())


def validate_fort(data):
    """Validate fort dict {'blocks': [...]}. Returns (ok, msg, parsed_blocks, total_cost)."""
    if not isinstance(data, dict) or "blocks" not in data or not isinstance(data["blocks"], list):
        return False, "Invalid top-level JSON structure", [], 0
    seen = set()
    total_cost = 0
    parsed = []
    for i, b in enumerate(data["blocks"]):
        if not isinstance(b, dict):
            return False, f"Block {i} not a dict", [], 0
        x, y, z, t = b.get("x"), b.get("y"), b.get("z"), b.get("type")
        if not (isinstance(x, int) and isinstance(y, int) and isinstance(z, int)):
            return False, f"Block {i} non-int coords", [], 0
        if not (0 <= x <= 23 and 0 <= y <= 23 and 0 <= z <= 9):
            return False, f"Block {i} outside grid: {(x,y,z)}", [], 0
        if is_core(x, y, z):
            return False, f"Block {i} inside core: {(x,y,z)}", [], 0
        if t not in COSTS:
            return False, f"Block {i} unknown type: {t}", [], 0
        idx = cell_idx(x, y, z)
        if idx in seen:
            return False, f"Block {i} duplicate cell: {(x,y,z)}", [], 0
        seen.add(idx)
        total_cost += COSTS[t]
        parsed.append((idx, t, COSTS[t], STRENGTHS[t]))
    if total_cost > BUDGET:
        return False, f"Over budget: {total_cost} > {BUDGET}", [], total_cost
    supported = compute_supported_indices(seen)
    if len(supported) != len(seen):
        unsup = seen - supported
        ex = idx_to_xyz(next(iter(unsup)))
        return False, f"Unsupported blocks ({len(unsup)}), e.g. {ex}", [], total_cost
    return True, "OK", parsed, total_cost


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


def trace_parabola_cells(x0, y0, xt, yt, h_mid):
    """Return ordered tuple of cell indices along parabola from t=0 until z<=0 or outside x/y [0,24]."""
    vx = xt - x0
    vy = yt - y0
    # z(t) = a*t^2 + b*t + 0.5
    a = 3.0 - 4.0 * h_mid
    b = 4.0 * h_mid - 2.5
    c = 0.5

    # Find t_end > 0 where z(t) == 0: a*t^2 + b*t + 0.5 = 0
    disc = b * b - 4.0 * a * c
    sqrt_disc = math.sqrt(max(0.0, disc))
    # Since a < 0 and c = 0.5 > 0, roots have opposite signs; positive root is (-b - sqrt_disc) / (2*a)
    t_end = (-b - sqrt_disc) / (2.0 * a)

    # Also clamp t_end by leaving [0, 24] in x or y (for t > 0)
    if vx > 1e-12:
        tx_out = (24.0 - x0) / vx
        if tx_out > 1e-12:
            t_end = min(t_end, tx_out)
    elif vx < -1e-12:
        tx_out = (0.0 - x0) / vx
        if tx_out > 1e-12:
            t_end = min(t_end, tx_out)

    if vy > 1e-12:
        ty_out = (24.0 - y0) / vy
        if ty_out > 1e-12:
            t_end = min(t_end, ty_out)
    elif vy < -1e-12:
        ty_out = (0.0 - y0) / vy
        if ty_out > 1e-12:
            t_end = min(t_end, ty_out)

    ts = [0.0, t_end]
    # X integer crossings
    if abs(vx) > 1e-12:
        for k in range(1, 24):
            t = (k - x0) / vx
            if 0.0 < t < t_end:
                ts.append(t)
    # Y integer crossings
    if abs(vy) > 1e-12:
        for k in range(1, 24):
            t = (k - y0) / vy
            if 0.0 < t < t_end:
                ts.append(t)
    # Z integer crossings
    for k in range(1, 10):
        # a*t^2 + b*t + (0.5 - k) = 0
        d = b * b - 4.0 * a * (0.5 - k)
        if d >= 0.0:
            sd = math.sqrt(d)
            for t in ((-b + sd) / (2.0 * a), (-b - sd) / (2.0 * a)):
                if 0.0 < t < t_end:
                    ts.append(t)

    ts.sort()
    cells = []
    last = -1
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-12:
            continue
        tm = 0.5 * (t0 + t1)
        xm = x0 + vx * tm
        ym = y0 + vy * tm
        zm = (a * tm + b) * tm + 0.5
        ix = int(math.floor(xm))
        iy = int(math.floor(ym))
        iz = int(math.floor(zm))
        if 0 <= ix < 24 and 0 <= iy < 24 and 0 <= iz < 10:
            idx = cell_idx(ix, iy, iz)
            if idx != last:
                cells.append(idx)
                last = idx
                if IS_CORE[idx]:
                    # Neither boulders nor fire pots continue past the core
                    break
    return tuple(cells)


def trace_ram_cells(x0, y0, xt, yt):
    """Return ordered tuple of z=0 cell indices along line from (x0,y0) to (xt,yt) stopping at core."""
    vx = xt - x0
    vy = yt - y0
    t_end = 1.0
    ts = [0.0, t_end]
    if abs(vx) > 1e-12:
        for k in range(1, 24):
            t = (k - x0) / vx
            if 0.0 < t < t_end:
                ts.append(t)
    if abs(vy) > 1e-12:
        for k in range(1, 24):
            t = (k - y0) / vy
            if 0.0 < t < t_end:
                ts.append(t)
    ts.sort()
    cells = []
    last = -1
    for i in range(len(ts) - 1):
        t0, t1 = ts[i], ts[i + 1]
        if t1 - t0 < 1e-12:
            continue
        tm = 0.5 * (t0 + t1)
        ix = int(math.floor(x0 + vx * tm))
        iy = int(math.floor(y0 + vy * tm))
        if 0 <= ix < 24 and 0 <= iy < 24:
            idx = cell_idx(ix, iy, 0)
            if idx != last:
                cells.append(idx)
                last = idx
                if IS_CORE[idx]:
                    break
    return tuple(cells)


# Shot types: 0 = boulder, 1 = firepot, 2 = ram
def generate_siege(seed):
    """Precompute all 40 waves of a siege."""
    rng = random.Random(seed)
    waves = []
    for n in range(1, MAX_WAVES + 1):
        shots = []
        boulder_dmg = 60 + 6 * n
        for _ in range(4 + n):
            x0, y0 = random_edge_point(rng)
            xt = 12.0 + rng.gauss(0.0, 1.6)
            yt = 12.0 + rng.gauss(0.0, 1.6)
            h_mid = rng.uniform(3.0, 9.0)
            shots.append((0, boulder_dmg, trace_parabola_cells(x0, y0, xt, yt, h_mid)))
        if n % 2 == 0:
            for _ in range(n):
                x0, y0 = random_edge_point(rng)
                xt = 12.0 + rng.gauss(0.0, 2.4)
                yt = 12.0 + rng.gauss(0.0, 2.4)
                h_mid = rng.uniform(3.0, 9.0)
                shots.append((1, 0, trace_parabola_cells(x0, y0, xt, yt, h_mid)))
        rng.shuffle(shots)
        if n % 3 == 0:
            ram_dmg = 200 + 20 * n
            for _ in range(2):
                x0, y0 = random_edge_point(rng)
                xt = rng.uniform(11.1, 12.9)
                yt = rng.uniform(11.1, 12.9)
                shots.append((2, ram_dmg, trace_ram_cells(x0, y0, xt, yt)))
        waves.append(shots)
    return waves


def generate_sieges(num_sieges, base_seed=12345):
    return [generate_siege(base_seed + i) for i in range(num_sieges)]


def enforce_support_fast(hp_arr, present_list):
    """Remove unsupported blocks in-place from hp_arr; return updated present_list.
    Optimized: first check if all blocks sit strictly on directly-below support (common case!).
    """
    # Fast path: if every block in present_list has BELOW_IDX == -2 or hp_arr[BELOW_IDX] > 0,
    # Wait: if present_list isn't sorted by z, a topological check by z (0..9) takes linear time if no overhangs!
    # Let's run exact 0-1 BFS over present_list (only ~200-800 blocks, very fast!).
    dist = {}
    dq = deque()
    for idx in present_list:
        if hp_arr[idx] > 0:
            if IS_BASE_SUPPORT[idx]:
                dist[idx] = 0
                dq.append(idx)
    while dq:
        u = dq.popleft()
        du = dist[u]
        up = UP_NB[u]
        if up != -1 and hp_arr[up] > 0:
            if up not in dist or du < dist[up]:
                dist[up] = du
                dq.appendleft(up)
        if du < 2:
            nd = du + 1
            for v in SIDE_NBS[u]:
                if hp_arr[v] > 0 and (v not in dist or nd < dist[v]):
                    dist[v] = nd
                    dq.append(v)
    new_present = []
    for idx in present_list:
        if hp_arr[idx] > 0:
            if idx in dist:
                new_present.append(idx)
            else:
                hp_arr[idx] = 0
    return new_present


def simulate_one_siege(parsed_blocks, initial_cost, siege_waves, has_overhangs=True):
    """Simulate one siege. parsed_blocks = [(idx, type_str, cost, max_hp), ...]."""
    hp = [0] * N_CELLS
    is_wood = [False] * N_CELLS
    present = []
    for idx, t, cost, mhp in parsed_blocks:
        hp[idx] = mhp
        if t == "wood":
            is_wood[idx] = True
        present.append(idx)

    # Check if ANY block in the fort design is an overhang (i.e., BELOW_IDX >= 0 and BELOW_IDX not in fort).
    # Wait: even if every block in fort.json has a block below it initially, if the block below breaks during
    # a wave, the upper block CAN stay standing via sideways support from adjacent columns!
    # So we MUST always do full sideways support checks whenever a block breaks!

    coins = BUDGET - initial_cost
    core_hp = 100

    for w_idx, shots in enumerate(siege_waves):
        for stype, dmg, path in shots:
            if stype == 0 or stype == 2:  # boulder or ram
                rem = dmg
                for idx in path:
                    if IS_CORE[idx]:
                        core_hp -= rem
                        break
                    bhp = hp[idx]
                    if bhp > 0:
                        if bhp > rem:
                            hp[idx] = bhp - rem
                            break
                        else:
                            rem -= bhp
                            hp[idx] = 0
                            # Check support immediately before shot goes on!
                            # Quick check: does this broken block support anything above or sideways?
                            up = UP_NB[idx]
                            needs_check = (up != -1 and hp[up] > 0)
                            if not needs_check:
                                for nb in SIDE_NBS[idx]:
                                    if hp[nb] > 0:
                                        needs_check = True
                                        break
                            if needs_check:
                                present = enforce_support_fast(hp, present)
                            if rem == 0:
                                break
                if core_hp <= 0:
                    return w_idx
            else:  # fire pot
                for idx in path:
                    if IS_CORE[idx]:
                        break
                    if hp[idx] > 0:
                        if is_wood[idx]:
                            # BFS burn up to 8 connected wood blocks
                            burned = [idx]
                            hp[idx] = 0
                            q_idx = 0
                            while q_idx < len(burned) and len(burned) < 8:
                                u = burned[q_idx]
                                q_idx += 1
                                for v in FIRE_NBS[u]:
                                    if hp[v] > 0 and is_wood[v]:
                                        hp[v] = 0
                                        burned.append(v)
                                        if len(burned) == 8:
                                            break
                            present = enforce_support_fast(hp, present)
                        break

        # Wave survived! Repair pass (if not after wave 40)
        if w_idx + 1 < MAX_WAVES and coins > 0:
            repaired_any = False
            for idx, t, cost, mhp in parsed_blocks:
                if hp[idx] == 0 and coins >= cost:
                    b_idx = BELOW_IDX[idx]
                    if b_idx == -2 or hp[b_idx] > 0:
                        hp[idx] = mhp
                        coins -= cost
                        repaired_any = True
                        if coins == 0:
                            break
            if repaired_any:
                present = [idx for idx, _, _, _ in parsed_blocks if hp[idx] > 0]

    return MAX_WAVES


def evaluate_fort(data, sieges):
    ok, msg, parsed, cost = validate_fort(data)
    if not ok:
        raise ValueError(msg)
    scores = [simulate_one_siege(parsed, cost, s) for s in sieges]
    mean = sum(scores) / len(scores)
    se = math.sqrt(sum((x - mean) ** 2 for x in scores) / (len(scores) * max(1, len(scores) - 1)))
    return mean, se, scores


if __name__ == "__main__":
    import time
    with open("fort.json") as f:
        data = json.load(f)
    ok, msg, parsed, cost = validate_fort(data)
    print(f"Valid: {ok} ({msg}), blocks={len(parsed)}, cost={cost}, repair={1000-cost}")
    t0 = time.time()
    sieges = generate_sieges(100, base_seed=42)
    t1 = time.time()
    mean, se, scores = evaluate_fort(data, sieges)
    t2 = time.time()
    print(f"Precompute 100 sieges: {t1-t0:.2f}s | Sim 100 sieges: {t2-t1:.2f}s")
    print(f"Mean score: {mean:.2f} +/- {se:.2f} (min={min(scores)}, max={max(scores)})")
