import math, random, time
from sim import Simulator, save_fort

# Fast 150-siege train simulator (~4.5ms/eval -> ~220 evals/sec -> ~9000 evals in 40s!)
sim_train = Simulator(n_sieges=150, seed=77777)
sim_val = Simulator(n_sieges=800, seed=999999)

# Build list of all candidate symmetry classes (dmin, dmax, z)
# Inner 3D region: dmax in {0.5, 1.5, 2.5, 3.5, 4.5}, z in 0..6
# Outer z=0 ram region: dmax in {5.5, 6.5, 7.5, 8.5, 9.5, 10.5}, z = 0
CLASSES = []
for r in range(1, 12):
    dmax = r - 0.5
    max_z = 6 if r <= 4 else (3 if r == 5 else 0)
    k = 0.5
    while k <= dmax:
        for z in range(0, max_z + 1):
            if r == 1 and z in (0, 1):
                continue # core
            CLASSES.append((k, dmax, z))
        k += 1.0

CLASS_CELLS = {}
for c_idx, (dmin, dmax, z) in enumerate(CLASSES):
    cells = []
    for x in range(24):
        for y in range(24):
            if min(abs(x - 11.5), abs(y - 11.5)) == dmin and max(abs(x - 11.5), abs(y - 11.5)) == dmax:
                cells.append((x, y, z))
    CLASS_CELLS[c_idx] = cells

MATS_INNER = [0, 1, 2, 3, 12, 21, 120]
MATS_Z0 = [0, 1, 2, 3, 12, 120]

def resolve(mat, x, y, z):
    if mat in (0, 1, 2, 3): return mat
    if mat == 12: return 1 if (x + y + z) % 2 == 0 else 2
    if mat == 21: return 2 if (x + y + z) % 2 == 0 else 1
    if mat == 120: return 2 if (x + 2 * y + z) % 5 == 0 else 1
    return 0

def state_to_blocks(state, prio_weights=None):
    bd = {}
    for c_idx, mat in enumerate(state):
        if mat == 0: continue
        for (x, y, z) in CLASS_CELLS[c_idx]:
            m = resolve(mat, x, y, z)
            if m:
                bd[(x, y, z)] = m
    if not bd:
        return []
    # Sort bottom-up per column with priority
    by_col = {}
    for (x, y, z), t in bd.items():
        by_col.setdefault((x, y), []).append((z, t))
    items = []
    for (x, y), zlist in by_col.items():
        zlist.sort()
        dmin = min(abs(x - 11.5), abs(y - 11.5))
        dmax = max(abs(x - 11.5), abs(y - 11.5))
        cur_max = -1e18
        for z, t in zlist:
            if prio_weights is not None:
                rk = prio_weights.get((dmin, dmax, z), dmax * 10.0 + dmin * 2.0 + z * 0.5)
            else:
                rk = dmax * 10.0 + dmin * 2.0 + z * 0.5
            if rk > cur_max:
                cur_max = rk
            items.append((cur_max, z, x, y, t))
    items.sort()
    return [(x, y, z, t) for (_, z, x, y, t) in items]

# Seed initial state from Comp4!
init_state = [0] * len(CLASSES)
for idx_c, (dmin, dmax, z) in enumerate(CLASSES):
    if dmax == 0.5 and z in (2, 3, 4, 5): init_state[idx_c] = 2
    elif dmax == 1.5 and dmin == 0.5 and z in (0, 1, 2, 3, 4): init_state[idx_c] = 2
    elif dmax == 1.5 and dmin == 1.5 and z in (0, 1, 2, 3): init_state[idx_c] = 2
    elif dmax == 2.5 and dmin in (0.5, 1.5) and z in (0, 1, 2, 3): init_state[idx_c] = 2
    elif dmax in (3.5, 4.5, 5.5) and dmin <= 3.5 and z == 0: init_state[idx_c] = 2

best_blocks = state_to_blocks(init_state)
best_score = sim_train.evaluate(best_blocks)
print(f"Start Comp4 train={best_score:.4f}, val={sim_val.evaluate(best_blocks):.4f}, cost={sim_train.validate(best_blocks)[1]}")

cur_state = list(init_state)
cur_score = best_score
best_state = list(init_state)

random.seed(42)
t_start = time.time()
TIME_BUDGET = 38.0
iters = 0
accepted = 0

# Group classes by column (dmin, dmax) for smart column grow/shrink moves too!
COLS = {}
for idx_c, (dmin, dmax, z) in enumerate(CLASSES):
    COLS.setdefault((dmin, dmax), []).append((z, idx_c))
for k in COLS:
    COLS[k].sort()
COL_KEYS = list(COLS.keys())

while True:
    elapsed = time.time() - t_start
    if elapsed > TIME_BUDGET:
        break
    frac = elapsed / TIME_BUDGET
    temp = 0.12 * ((0.005 / 0.12) ** frac)

    cand = list(cur_state)
    mv = random.random()
    if mv < 0.50:
        # Mutate 1 class
        ci = random.randrange(len(CLASSES))
        _, dmax, z = CLASSES[ci]
        choices = MATS_Z0 if z == 0 and dmax >= 4.5 else MATS_INNER
        cand[ci] = random.choice(choices)
    elif mv < 0.80:
        # Column height / material mutation (ensures grounded column!)
        ck = random.choice(COL_KEYS)
        col = COLS[ck]
        if random.random() < 0.5:
            # Grow or shrink top of column
            h = random.randint(0, len(col))
            mat = random.choice([1, 2, 12, 21, 120])
            for idx_in_col, (z, ci) in enumerate(col):
                if idx_in_col < h:
                    if cand[ci] == 0: cand[ci] = mat
                else:
                    cand[ci] = 0
        else:
            # Change non-zero cells in column to new material
            mat = random.choice(MATS_INNER)
            for z, ci in col:
                if cand[ci] != 0:
                    cand[ci] = mat
    else:
        # Simultaneous 2-class swap/mutate (e.g. trade outer cost for inner height)
        c1 = random.randrange(len(CLASSES))
        c2 = random.randrange(len(CLASSES))
        cand[c1] = 0
        _, dmax2, z2 = CLASSES[c2]
        cand[c2] = random.choice(MATS_Z0 if z2 == 0 and dmax2 >= 4.5 else [1, 2, 3, 12, 21, 120])

    blocks = state_to_blocks(cand)
    if not blocks:
        continue
    err, cost = sim_train.validate(blocks)
    if err != 0:
        continue
    iters += 1
    sc = sim_train.evaluate(blocks)
    diff = sc - cur_score
    if diff >= 0 or random.random() < math.exp(diff / temp):
        cur_state = cand
        cur_score = sc
        accepted += 1
        if sc > best_score:
            best_score = sc
            best_state = list(cand)
            best_blocks = blocks
            print(f"[{elapsed:4.1f}s it={iters}] NEW BEST train={sc:.4f} cost={cost} n={len(blocks)}")

print(f"\nSA finished {iters} valid evals ({accepted} accepted) in {time.time()-t_start:.1f}s")
val_before_prio = sim_val.evaluate(best_blocks)
print(f"Best SA state: train={best_score:.4f}, val800={val_before_prio:.4f}, cost={sim_val.validate(best_blocks)[1]}")

# Now optimize REPAIR PRIORITY WEIGHTS on active classes!
active_classes = [CLASSES[i] for i, m in enumerate(best_state) if m != 0]
best_prio = {c: (c[1] * 10.0 + c[0] * 2.0 + c[2] * 0.5) for c in active_classes}
best_val_blocks = state_to_blocks(best_state, best_prio)
best_prio_train = sim_train.evaluate(best_val_blocks)

t_p = time.time()
p_iters = 0
while time.time() - t_p < 7.0:
    cand_prio = dict(best_prio)
    for _ in range(random.randint(1, 3)):
        c = random.choice(active_classes)
        cand_prio[c] = random.uniform(0.0, 100.0)
    b = state_to_blocks(best_state, cand_prio)
    sc = sim_train.evaluate(b)
    p_iters += 1
    if sc > best_prio_train:
        best_prio_train = sc
        best_prio = cand_prio
        best_val_blocks = b
        print(f"  [prio it={p_iters}] train={sc:.4f}")

val_after_prio = sim_val.evaluate(best_val_blocks)
print(f"After prio opt ({p_iters} evals): train={best_prio_train:.4f}, val800={val_after_prio:.4f}")

final_blocks = best_val_blocks if val_after_prio >= val_before_prio else best_blocks
print("Chosen final val800:", max(val_after_prio, val_before_prio), "validate:", sim_val.validate(final_blocks))
for i, m in enumerate(best_state):
    if m != 0:
        print(f"  class {CLASSES[i]}: mat={m}")
save_fort(final_blocks, "fort_sa.json")
