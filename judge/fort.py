#!/usr/bin/env python3
"""ArenaCheck, vorm 1: fort tegen golven. De jury van de wedstrijd: zelfde fort + zelfde seed = zelfde uitslag.

De deelnemers krijgen dit bestand nooit te zien (motor/doos.py en motor/deelnemers.py); zij lezen motor/opdracht-fort.md.
Elke waarde in REGELS staat ook in die opdracht; toetsen/test_motor.py bewaakt dat.

    python3 motor/fort.py fort.json                 controle en kosten
    python3 motor/fort.py fort.json --seed 7        één belegering, met verloop
    python3 motor/fort.py fort.json --log uit.json --seed 7   volledig verslag voor de render
"""
import hashlib, json, math, random, sys
from collections import deque

REGELS = dict(
    breedte=24, hoogte=10, budget=1000, kern_hp=100, uitkraging=2, max_golven=40,
    kosten=dict(wood=1, stone=3, iron=14), sterkte=dict(wood=30, stone=80, iron=240),
    keien_basis=4, keien_per_golf=1, kei_schade=60, kei_schade_per_golf=6, spreiding=1.6, top_min=3.0, top_max=9.0,
    ram_elke=3, rammen=2, ram_schade=200, ram_schade_per_golf=20,
    vuur_elke=2, vuurpotten=2, vuur_bereik=8,
)
KERN = frozenset((x, y, z) for x in (11, 12) for y in (11, 12) for z in (0, 1))
KERN_TOP = frozenset((x, y, 1) for x in (11, 12) for y in (11, 12))
ZIJ = ((1, 0), (-1, 0), (0, 1), (0, -1))


class Ongeldig(ValueError):
    """Het ontwerp voldoet niet aan de regels; de tekst gaat letterlijk naar de deelnemer."""


def draagkaart(cellen, max_uit):
    """Afstand tot een dragende kolom per blok; wat er niet in staat, valt."""
    d, rij = {}, deque()
    for c in sorted(cellen):
        if c[2] == 0 or (c[0], c[1], c[2] - 1) in KERN_TOP: d[c] = 0; rij.append(c)
    while rij:
        x, y, z = c = rij.popleft(); n = d[c]
        boven = (x, y, z + 1)
        # recht omhoog kost niets (vooraan in de rij), opzij kost één
        if boven in cellen and d.get(boven, 99) > n: d[boven] = n; rij.appendleft(boven)
        if n < max_uit:
            for dx, dy in ZIJ:
                o = (x + dx, y + dy, z)
                if o in cellen and d.get(o, 99) > n + 1: d[o] = n + 1; rij.append(o)
    return d


def lees(data):
    """Controleert een ontwerp en geeft (lijst van (cel, soort) in volgorde van inlevering, kosten)."""
    R = REGELS
    if not isinstance(data, dict) or not isinstance(data.get("blocks"), list): raise Ongeldig('the file must be {"blocks": [...]}')
    uit, gezien, kosten = [], set(), 0
    for i, b in enumerate(data["blocks"]):
        if not isinstance(b, dict): raise Ongeldig(f"block {i} is not an object")
        for k in "xyz":
            if type(b.get(k)) is not int: raise Ongeldig(f"block {i}: {k} must be a whole number")
        c = (b["x"], b["y"], b["z"]); soort = b.get("type")
        if soort not in R["kosten"]: raise Ongeldig(f"block {i}: unknown type {str(soort)[:20]!r}")
        if not (0 <= c[0] < R["breedte"] and 0 <= c[1] < R["breedte"] and 0 <= c[2] < R["hoogte"]): raise Ongeldig(f"block {i}: out of bounds {c}")
        if c in KERN: raise Ongeldig(f"block {i}: inside the core {c}")
        if c in gezien: raise Ongeldig(f"block {i}: two blocks at {c}")
        gezien.add(c); kosten += R["kosten"][soort]; uit.append((c, soort))
    if kosten > R["budget"]: raise Ongeldig(f"over budget: {kosten} > {R['budget']}")
    los = gezien - set(draagkaart(gezien, R["uitkraging"]))
    if los: raise Ongeldig(f"{len(los)} unsupported block(s), for example {min(los)}")
    return uit, kosten


def lees_bestand(pad):
    try: data = json.load(open(pad, encoding="utf-8"))
    except (OSError, ValueError) as e: raise Ongeldig(f"cannot read the file as JSON: {type(e).__name__}")
    return lees(data)


def rand(rng):
    kant, p = rng.randrange(4), rng.uniform(0.5, REGELS["breedte"] - 0.5); w = REGELS["breedte"]
    return [(p, 0.0), (p, w - 0.01), (0.0, p), (w - 0.01, p)][kant]


def cellen_langs(punten):
    uit = []
    for x, y, z in punten:
        c = (math.floor(x), math.floor(y), math.floor(z))
        if not uit or uit[-1] != c: uit.append(c)
    return uit


def baan(schot, n=240):
    """Punten van de baan; dezelfde formule gebruikt de render, zodat beeld en uitslag gelijk zijn."""
    (sx, sy), (tx, ty) = schot["van"], schot["naar"]
    if schot["soort"] == "ram": return [(sx + (tx - sx) * i / n, sy + (ty - sy) * i / n, 0.5) for i in range(n + 1)]
    z0, z1, h = 0.5, 1.0, schot["top"]
    # parabool door begin, top en doel; het doel ligt op kernhoogte, daarna valt hij door tot de grond
    a = 4 * (h - (z0 + z1) / 2)
    uit = []
    for i in range(int(n * 1.25) + 1):
        t = i / n; z = z0 + (z1 - z0) * t + a * t * (1 - t)
        if z < 0: break
        uit.append((sx + (tx - sx) * t, sy + (ty - sy) * t, z))
    return uit


def schoten(seed, golf):
    """De golf hangt alleen af van seed en golfnummer, nooit van het fort: elk fort krijgt precies dezelfde schoten."""
    R = REGELS; rng = random.Random(f"arenacheck-fort-{seed}-{golf}"); uit = []
    mid = R["breedte"] / 2
    for _ in range(R["keien_basis"] + R["keien_per_golf"] * golf):
        uit.append(dict(soort="kei", van=rand(rng), naar=(rng.gauss(mid, R["spreiding"]), rng.gauss(mid, R["spreiding"])),
                        top=rng.uniform(R["top_min"], R["top_max"]), schade=R["kei_schade"] + R["kei_schade_per_golf"] * golf))
    if golf % R["vuur_elke"] == 0:
        for _ in range(R["vuurpotten"] * (golf // R["vuur_elke"])):
            uit.append(dict(soort="vuur", van=rand(rng), naar=(rng.gauss(mid, R["spreiding"] * 1.5), rng.gauss(mid, R["spreiding"] * 1.5)),
                            top=rng.uniform(R["top_min"], R["top_max"]), schade=0))
    rng.shuffle(uit)
    if golf % R["ram_elke"] == 0:
        for _ in range(R["rammen"]):
            uit.append(dict(soort="ram", van=rand(rng), naar=(mid + rng.uniform(-.9, .9), mid + rng.uniform(-.9, .9)), top=0.5,
                            schade=R["ram_schade"] + R["ram_schade_per_golf"] * golf))
    return uit


_BANEN = {}


def golf_met_banen(seed, golf):
    k = (seed, golf)
    if k not in _BANEN:
        if len(_BANEN) > 6000: _BANEN.clear()
        _BANEN[k] = [(s, cellen_langs(baan(s))) for s in schoten(seed, golf)]
    return _BANEN[k]


def beleg(ontwerp, seed, log=None):
    """Speelt één belegering. Geeft het aantal volledig overleefde golven. `log` (lijst) krijgt elk feit voor de render."""
    R = REGELS; lijst, kosten = ontwerp
    soort = dict(lijst); hp = {c: R["sterkte"][s] for c, s in lijst}; kern = R["kern_hp"]; reserve = R["budget"] - kosten

    def instorten():
        blijft = draagkaart(hp, R["uitkraging"]); weg = sorted(c for c in hp if c not in blijft)
        for c in weg: del hp[c]
        return weg

    golf = 0
    while golf < R["max_golven"]:
        golf += 1
        for nr, (s, cellen) in enumerate(golf_met_banen(seed, golf)):
            schade, raak, weg, brand, kernschade, eind = s["schade"], [], [], [], 0, None
            for c in cellen:
                if c in KERN:
                    if s["soort"] != "vuur": kernschade = schade
                    eind = c; break
                if c not in hp: continue
                eind = c
                if s["soort"] == "vuur":
                    if soort[c] == "wood":
                        rij, brand = deque([c]), [c]
                        while rij and len(brand) < R["vuur_bereik"]:
                            x, y, z = rij.popleft()
                            for o in ((x, y, z + 1), (x + 1, y, z), (x - 1, y, z), (x, y + 1, z), (x, y - 1, z), (x, y, z - 1)):
                                if o in hp and soort[o] == "wood" and o not in brand and len(brand) < R["vuur_bereik"]: brand.append(o); rij.append(o)
                        for o in brand: del hp[o]
                        weg = instorten()
                    break
                neemt = min(hp[c], schade); hp[c] -= neemt; schade -= neemt; kapot = hp[c] <= 0
                raak.append([c, neemt, kapot])
                if kapot: del hp[c]; weg += instorten()
                if schade <= 0: break
            kern -= kernschade
            if log is not None:
                log.append(dict(golf=golf, nr=nr, soort=s["soort"], van=s["van"], naar=s["naar"], top=s["top"], schade=s["schade"],
                                raak=raak, stort=weg, brand=brand, kernschade=kernschade, eind=eind, kern=max(0, kern)))
            if kern <= 0: return golf - 1
        # herstel: wat niet is uitgegeven, betaalt het terugzetten, in de volgorde van het ontwerp
        terug = []
        for c, st in lijst:
            if c in hp: continue
            prijs = R["kosten"][st]
            if prijs > reserve: continue
            x, y, z = c
            if z == 0 or (x, y, z - 1) in hp or (x, y, z - 1) in KERN_TOP: hp[c] = R["sterkte"][st]; reserve -= prijs; terug.append(c)
        if log is not None: log.append(dict(golf=golf, soort="herstel", terug=terug, reserve=reserve, kern=kern, blokken=len(hp)))
    return golf


def scores(ontwerp, seeds): return [beleg(ontwerp, s) for s in seeds]


def vergelijk(a, b):
    """Gepaard over dezelfde seeds: (verschil, standaardfout, uitslag). Winst pas boven twee keer de standaardfout."""
    if len(a) != len(b) or len(a) < 2: raise ValueError("twee even lange reeksen nodig")
    d = [x - y for x, y in zip(a, b)]; m = sum(d) / len(d)
    se = math.sqrt(sum((x - m) ** 2 for x in d) / (len(d) - 1) / len(d))
    return m, se, "gelijkspel" if abs(m) <= 2 * se else ("a" if m > 0 else "b")


def handtekening(pad): return hashlib.sha256(open(pad, "rb").read()).hexdigest()


if __name__ == "__main__":
    arg = sys.argv[1:]
    if not arg: sys.exit(__doc__)
    try: ontwerp = lees_bestand(arg[0])
    except Ongeldig as e: sys.exit(f"INVALID DESIGN: {e}")
    print(f"geldig: {len(ontwerp[0])} blokken, kosten {ontwerp[1]}, reserve {REGELS['budget'] - ontwerp[1]}")
    if "--seed" in arg:
        seed = int(arg[arg.index("--seed") + 1]); log = []; n = beleg(ontwerp, seed, log)
        print(f"seed {seed}: {n} golven overleefd")
        if "--log" in arg:
            json.dump(dict(regels=REGELS, seed=seed, score=n, fort_sha256=handtekening(arg[0]), motor_sha256=handtekening(__file__),
                           blokken=[[*c, s] for c, s in ontwerp[0]], feiten=log), open(arg[arg.index("--log") + 1], "w"))
