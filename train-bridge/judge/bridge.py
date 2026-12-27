#!/usr/bin/env python3
"""ArenaCheck, contest form 3: the train bridge. This is the judge. There is no luck in it: same bridge = same result.

The models never see this file; they get the task text, which is generated from RULES below (task.py).
Only the Python standard library is used, so anyone can rerun a result.

    python3 bridge.py bridge.json                 the heaviest train it carries, and what broke
"""
import hashlib, json, math, sys

RULES = dict(
    budget=800,
    piece=4, pieces=12,                                   # track: 12 pieces of 4 m, joints T0 ... T12 at height 0
    walls=(-4, -8),                                       # fixed points in both rock walls (L1, L2 and R1, R2)
    bank=12,                                              # fixed points on the banks, 12 m behind the edge (LB and RB)
    low=-12, high=16,                                     # own joints stay between these heights
    max_joints=40, max_beams=150, min_length=0.5, max_length=30,
    materials=dict(                                       # price and weight per metre, limits in tons, buckle: limit = buckle / length^2
        wood=dict(price=1, weight=0.05, pull=40, push=40, buckle=1000, stiffness=10000),
        steel=dict(price=5, weight=0.10, pull=200, push=200, buckle=6000, stiffness=80000),
        cable=dict(price=1.5, weight=0.02, pull=100, push=0, buckle=0, stiffness=20000),
    ),
    track=dict(weight=0.25, pull=150, push=150, stiffness=80000),
    move=1.0,                                             # the bridge has collapsed when any joint moves more than this, sideways or up and down, in metres
    loco=12, car=2, cars=4, step=1, most=2000,            # tons; every vehicle has two axles, all axles 4 m apart; one ton more after every crossing
)


class Invalid(ValueError):
    """The design breaks a rule. The text goes to the model as it is."""


def given():
    """The joints that are already there: name -> (x, y). Fixed ones cannot move."""
    R = RULES; w = R["piece"] * R["pieces"]
    d = {f"T{i}": (float(i * R["piece"]), 0.0) for i in range(R["pieces"] + 1)}
    for i, y in enumerate(R["walls"], 1): d[f"L{i}"] = (0.0, float(y)); d[f"R{i}"] = (float(w), float(y))
    d["LB"] = (-float(R["bank"]), 0.0); d["RB"] = (float(w + R["bank"]), 0.0)
    return d


FIXED = {n for n in given() if n[0] in "LR"} | {"T0", f"T{RULES['pieces']}"}      # exactly these eight; a joint of your own is never fixed, whatever its name
def fixed(name): return name in FIXED


class Design:
    def __init__(self, joints, beams, cost): self.joints, self.beams, self.cost = joints, beams, cost


def _number(v): return type(v) in (int, float) and -1e6 < v < 1e6      # also refuses nan and infinity


def read(data):
    """Checks a design. Returns a Design or raises Invalid."""
    R = RULES; w = R["piece"] * R["pieces"]
    if not isinstance(data, dict) or not isinstance(data.get("joints"), dict) or not isinstance(data.get("beams"), list): raise Invalid('the file must be {"joints": {...}, "beams": [...]}')
    all_ = given(); own = data["joints"]
    if len(own) > R["max_joints"]: raise Invalid(f"{len(own)} joints, at most {R['max_joints']}")
    for n, p in own.items():
        if n in all_: raise Invalid(f"joint {n!r}: this name is already taken")
        if not (1 <= len(n) <= 8 and n.isascii() and n.isalnum()): raise Invalid(f"joint {n[:12]!r}: a name is 1 to 8 letters or digits")
        if not (isinstance(p, list) and len(p) == 2 and _number(p[0]) and _number(p[1])): raise Invalid(f"joint {n!r}: position must be [x, y]")
        x, y = round(float(p[0]), 1) + 0.0, round(float(p[1]), 1) + 0.0
        if not (-R["bank"] <= x <= w + R["bank"] and R["low"] <= y <= R["high"]): raise Invalid(f"joint {n!r}: outside the building area")
        if y < 0 and not 0 <= x <= w: raise Invalid(f"joint {n!r}: inside the rock")
        all_[n] = (x, y)
    at = {}
    for n, p in all_.items():
        if p in at: raise Invalid(f"joints {at[p]!r} and {n!r} are at the same place")
        at[p] = n
    beams, cost = [], 0.0
    if len(data["beams"]) > R["max_beams"]: raise Invalid(f"{len(data['beams'])} beams, at most {R['max_beams']}")
    for i, b in enumerate(data["beams"]):
        if not (isinstance(b, list) and len(b) == 3 and all(isinstance(v, str) for v in b)): raise Invalid(f'beam {i}: must be ["joint", "joint", "material"]')
        a, c, m = b
        for n in (a, c):
            if n not in all_: raise Invalid(f"beam {i}: unknown joint {n[:12]!r}")
        if m not in R["materials"]: raise Invalid(f"beam {i}: unknown material {m[:12]!r}")
        if a == c: raise Invalid(f"beam {i}: both ends at joint {a!r}")
        (x1, y1), (x2, y2) = all_[a], all_[c]; L = math.sqrt((x2 - x1) ** 2 + (y2 - y1) ** 2)
        if not R["min_length"] - 1e-6 <= L <= R["max_length"] + 1e-6: raise Invalid(f"beam {i}: {L:.1f} m long, must be {R['min_length']} to {R['max_length']} m")
        for s, edge in ((1, 0.0), (-1, float(w))):         # the part of the beam behind each rock wall may not be below the ground; along the wall or the ground is fine
            (u1, v1), (u2, v2) = sorted((((x1 - edge) * s, y1), ((x2 - edge) * s, y2)))
            if u1 < 0 and (min(v1, v2) if u2 <= 0 else min(v1, v1 + (v2 - v1) * -u1 / (u2 - u1))) < -1e-9: raise Invalid(f"beam {i}: cuts through the rock")
        beams.append((a, c, m)); cost += L * R["materials"][m]["price"]
    if cost > R["budget"] + 1e-6: raise Invalid(f"cost {cost:.1f}, budget {R['budget']}")
    used = {n for a, c, _ in beams for n in (a, c)}
    for n in own:
        if n not in used: raise Invalid(f"joint {n!r} is not used by any beam")
    return Design(all_, beams, round(cost, 1))


def solve(A, B):
    """Gauss with partial pivoting; A and B are lists of rows. Returns X, or (None, column) if A is singular."""
    n = len(A); A = [r[:] for r in A]; B = [r[:] for r in B]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(A[r][c]))
        if abs(A[p][c]) < 1e-10: return None, c
        if p != c: A[c], A[p] = A[p], A[c]; B[c], B[p] = B[p], B[c]
        piv, row, rhs = A[c][c], A[c], B[c]
        for r in range(c + 1, n):
            f = A[r][c] / piv
            if f:
                Ar, Br = A[r], B[r]
                A[r] = [0.0] * (c + 1) + [Ar[j] - f * row[j] for j in range(c + 1, n)]
                B[r] = [u - f * v for u, v in zip(Br, rhs)]
    for c in range(n - 1, -1, -1):
        piv = A[c][c]; B[c] = [v / piv for v in B[c]]; row = B[c]
        for r in range(c):
            f = A[r][c]
            if f: B[r] = [u - f * v for u, v in zip(B[r], row)]
    return B, None


REST = 1e-8                                               # a broken beam or a slack cable keeps this part of its stiffness: too little to hold anything, but a joint that came loose then moves very far instead of leaving equations without an answer
SAME = 1e-5                                               # differences smaller than one part in 100,000 do not count: never let the last digit of a computer decide


class Bridge:
    """The linear truss model: free hinges, loads on the joints, small movements, cables only pull.

    Every list of results has one number per beam (force in tons, pull is positive) followed by two per free joint
    (how far it moves sideways and up, in metres)."""

    def __init__(self, design):
        R = RULES; self.design = design; n = R["pieces"]; J = design.joints
        self.members = [(f"T{i}", f"T{i + 1}", "track") for i in range(n)] + design.beams
        names = [m for m in J if not fixed(m)]; dof = {m: 2 * i for i, m in enumerate(names)}; N = 2 * len(names); self.names = names
        K = [[0.0] * N for _ in range(N)]; dead = [0.0] * N
        self.k, self.vec, self.pull, self.push, self.length = [], [], [], [], []
        for a, c, m in self.members:
            t = R["track"] if m == "track" else R["materials"][m]
            (x1, y1), (x2, y2) = J[a], J[c]; L = math.sqrt((x2 - x1) ** 2 + (y2 - y1) ** 2); k = t["stiffness"] / L
            v = []                                                 # elongation = sum(v * movement)
            for j, s in ((a, -1.0), (c, 1.0)):
                if j in dof: v += [(dof[j], s * (x2 - x1) / L), (dof[j] + 1, s * (y2 - y1) / L)]; dead[dof[j] + 1] -= t["weight"] * L / 2
            for p, u in v:
                for q, w in v: K[p][q] += k * u * w
            self.k.append(k); self.vec.append(v); self.length.append(L); self.pull.append(float(t["pull"]))
            self.push.append(float(t["push"]) if m == "track" else min(float(t["push"]), t["buckle"] / L ** 2))
        self.cable = [i for i, m in enumerate(self.members) if m[2] == "cable"]; M = self.M = len(self.members)
        self.limit = [self.pull + [R["move"]] * N, self.push + [R["move"]] * N]
        top = max(K[i][i] for i in range(N))
        inv, bad = solve([[v / top for v in r] for r in K], [[1.0 if i == j else 0.0 for j in range(N)] for i in range(N)])
        self.loose = None if inv else names[bad // 2]
        if not inv: return
        inv = [[v / top for v in r] for r in inv]; low = [dof[f"T{j}"] + 1 for j in range(1, n)]
        def result(u): return [k * sum(s * u[p] for p, s in v) for k, v in zip(self.k, self.vec)] + u
        size = M + N
        self.dead = result([sum(a * b for a, b in zip(r, dead)) for r in inv])                # own weight of the whole bridge
        def own(i):                                               # own weight of one beam, half on each end
            a, c, m = self.members[i]; t = R["track"] if m == "track" else R["materials"][m]; q = [dof[j] + 1 for j in (a, c) if j in dof]
            return result([-t["weight"] * self.length[i] / 2 * sum(r[p] for p in q) for r in inv])
        self.own = own
        self.unit = [[0.0] * size] + [result([-r[p] for r in inv]) for p in low] + [[0.0] * size]     # 1 t on each track joint
        self.pair = [result([sum(s * r[p] for p, s in v) for r in inv]) for v in self.vec]    # 1 t that pushes the two ends of each beam apart
        # per ton of vehicle c, with the front axle at track joint p
        self.places = n + 2 * (R["cars"] + 1)
        self.per_ton = [[[(a + b) / 2 for a, b in zip(self._at(p - 2 * c), self._at(p - 2 * c - 1))] for c in range(R["cars"] + 1)] for p in range(self.places)]

    def _at(self, j): return self.unit[j] if 0 <= j < len(self.unit) else self.unit[0]

    def without(self, full, out):
        """Results when the beams in out are gone; for those beams the number says how far they are pulled (+) or pushed (-) open."""
        if not out: return full[:]
        P = self.pair; g = 1.0 - REST
        Y, _ = solve([[(1.0 if r == s else 0.0) - g * P[s][r] for s in out] for r in out], [[full[r]] for r in out])
        V = full[:]
        for r, y in zip(out, Y): y = g * y[0]; V = [v + y * p for v, p in zip(V, P[r])]
        return V

    def settle(self, full, broken, slack):
        """Cables only pull: find the one set of slack cables in which no tight cable is pushed and no slack cable is pulled.
        full = results if every beam were still there. Returns (results, slack cables)."""
        slack = [s for s in slack if s not in broken]; cables = [c for c in self.cable if c not in broken]; turn = 0
        while True:
            V = self.without(full, broken + slack); wrong = [c for c in cables if (V[c] > 1e-7 if c in slack else V[c] < -1e-7)]
            if not wrong: break
            # the worst one first; after a while always the first in the list, which is proven to end (Murty 1974)
            c = max(wrong, key=lambda i: abs(V[i])) if turn < 3 * len(cables) else wrong[0]; turn += 1
            if c in slack: slack.remove(c)
            else: slack.append(c)
        for m in broken + slack: V[m] = 0.0
        return V, slack

    def run(self, log=None):
        """The train crosses, gets one ton heavier, crosses again, until it falls. Returns the weight of the heaviest train that got across."""
        R = RULES; n = R["pieces"]; M = self.M; cars = R["cars"]; weight = [float(R["loco"])] + [float(R["car"])] * cars; best = 0; load = 0
        if self.loose: return 0
        F = [[d + sum(w * u for w, u in zip(weight, us)) for d, us in zip(self.dead, zip(*self.per_ton[p]))] for p in range(self.places)]
        broken, slack = [], [[] for _ in range(self.places)]; pull, push = self.limit
        while True:
            total = R["loco"] + cars * R["car"] + load
            for p in range(self.places):
                while True:
                    V = F[p]
                    if broken or slack[p] or any(V[c] < -1e-7 for c in self.cable): V, slack[p] = self.settle(F[p], broken, slack[p])
                    over = [v / a if v >= 0 else -v / b if b else 0.0 for v, a, b in zip(V, pull, push)]
                    m = next((i for i in range(M, len(V)) if over[i] > 1 + SAME), None)      # a joint moves too far
                    if m is None:                                  # otherwise the beam that is furthest over its limit; when equal, the first in the list
                        top = max(over[:M])
                        if top <= 1 + SAME: break
                        m = next(i for i in range(M) if over[i] > 1 + SAME and over[i] >= top * (1 - SAME))
                    if log is not None and m < M: log.append(dict(train=total, place=p, beam=m, force=round(V[m], 3), limit=round(pull[m] if V[m] >= 0 else -push[m], 3)))
                    if m >= M or m < n:                            # a joint moves too far, or the track itself breaks: the bridge has collapsed
                        if log is not None: log.append(dict(train=total, place=p, falls=f"joint {self.names[(m - M) // 2]} moves more than {R['move']:g} m" if m >= M else "the track is broken"))
                        return best
                    broken.append(m); w = self.own(m)              # it drops out of the bridge, and its weight goes with it
                    for q in range(self.places): F[q] = [f - x for f, x in zip(F[q], w)]
            best = total
            if best >= R["most"]: return best
            c = cars - load % cars; load += R["step"]              # the next ton goes on car 4, 3, 2, 1, 4, 3, ...
            for p in range(self.places): F[p] = [f + R["step"] * u for f, u in zip(F[p], self.per_ton[p][c])]


def check(data):
    """read() plus the test that the bridge does not fold up by itself. Returns (design, bridge)."""
    d = read(data); b = Bridge(d)
    if b.loose: raise Invalid(f"the bridge folds up: joint {b.loose!r} can move freely")
    return d, b


MAX_BYTES = 2_000_000
def load(raw):
    """The one way in for a bridge.json, from its bytes. The test button, the handing in and the official result all use this, so they can never disagree. Returns (design, bridge) or raises Invalid."""
    if not raw: raise Invalid("there is no bridge.json, or it is empty")
    if len(raw) > MAX_BYTES: raise Invalid(f"bridge.json is larger than {MAX_BYTES:,} bytes")
    try: data = json.loads(raw.decode("utf-8-sig"))
    except (ValueError, RecursionError): raise Invalid("bridge.json is not valid JSON in UTF-8")
    return check(data)


def signature(path=__file__): return hashlib.sha256(open(path, "rb").read()).hexdigest()


def report(design, bridge):
    """One run in words: (tons, text)."""
    log = []; tons = bridge.run(log); out = []
    for e in log:
        where = f"with a {e['train']}-ton train, front axle at {'T%d' % e['place'] if e['place'] <= RULES['pieces'] else '%d m past T%d' % (RULES['piece'] * (e['place'] - RULES['pieces']), RULES['pieces'])}"
        if "beam" in e:
            a, c, m = bridge.members[e["beam"]]; name = f"track piece {a}-{c}" if m == "track" else f"beam {e['beam'] - RULES['pieces']} ({m}, {a}-{c})"
            out.append(f"{where}: {name} breaks, {'pulled' if e['force'] > 0 else 'pushed'} with {abs(e['force']):.1f} t, limit {abs(e['limit']):.1f} t")
        else: out.append(f"{where}: {e['falls']}, the bridge collapses")
    return tons, out


if __name__ == "__main__":
    try: d, b = check(json.load(open(sys.argv[1])))
    except (Invalid, ValueError, RecursionError) as e: sys.exit(f"INVALID DESIGN: {e}")
    tons, lines = report(d, b); print(f"valid, {len(d.beams)} beams, cost {d.cost} of {RULES['budget']}")
    for l in lines: print("  " + l)
    print(f"heaviest train across: {tons} tons")
