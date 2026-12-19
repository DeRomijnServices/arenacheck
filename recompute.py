#!/usr/bin/env python3
"""Recompute the whole contest from the handed-in forts and compare it with results.json.

    python3 recompute.py            needs Python 3.9 or newer, nothing else; takes a few minutes at most

Checks, in this order:
  1. every entry was made with this exact task text and this exact judge (SHA-256)
  2. every fort.json is the file that was handed in (SHA-256)
  3. the 100 official sieges follow from the hashes of all forts together, so nobody could know them in advance
  4. every score of every siege, the attempt that counts, the ranking and every pair
  5. the three extra tests from the film: no repairs, no repairs with four floors at most, the same repair money for all
Exit code 0 means everything is the same. Anything else prints what differs and exits with 1."""
import hashlib, itertools, json, multiprocessing, pathlib, statistics, sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "judge"))
sys.dont_write_bytecode = True
import fort                                                                        # the judge, byte for byte the file that ran

CONTEST = HERE / "contest-01"
SIEGES = 100


def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()


def draw(hashes, n=SIEGES):
    """The official sieges: a hash over the sorted hashes of all forts, then one number per siege."""
    base = hashlib.sha256("|".join(sorted(hashes)).encode()).hexdigest()
    return base, [int(hashlib.sha256(f"{base}|{i}".encode()).hexdigest()[:8], 16) for i in range(n)]


def play(job):
    path, seeds = job
    return fort.scores(fort.lees_bestand(path), seeds)


def entries():
    """{'opus-1': entry.json, ...} in a fixed order."""
    return {p.parent.name: json.loads(p.read_text(encoding="utf-8")) for p in sorted(CONTEST.glob("entries/*/entry.json"))}


def verdict(a, b, name_a, name_b):
    m, se, u = fort.vergelijk(a, b)
    return dict(difference=round(m, 3), standard_error=round(se, 3), result={"a": name_a, "b": name_b}.get(u, "draw"))


def main():
    wrong = []; want = json.loads((CONTEST / "results.json").read_text(encoding="utf-8")); all_ = entries()
    if sorted(all_) != sorted(want["entries"]): wrong.append("the list of entries is not the list in results.json")
    judge, task = sha(HERE / "judge" / "fort.py"), sha(CONTEST / "task.md")
    for k, e in all_.items():
        if e["judge_sha256"] != judge: wrong.append(f"{k}: played with another judge")
        if e["task_sha256"] != task: wrong.append(f"{k}: played with another task text")
        if e["fort_sha256"] != sha(CONTEST / "entries" / k / "fort.json"): wrong.append(f"{k}: fort.json is not the file that was handed in")
    base, seeds = draw([e["fort_sha256"] for e in all_.values()])
    if (base, seeds) != (want["seed_base"], want["seeds"]): wrong.append("the official sieges do not follow from the forts")
    print(f"{len(all_)} forts, {SIEGES} sieges each ...", flush=True)
    with multiprocessing.Pool() as pool:
        points = dict(zip(all_, pool.map(play, [(str(CONTEST / "entries" / k / "fort.json"), seeds) for k in all_])))
    for k, p in points.items():
        if p != want["entries"][k]["waves"]: wrong.append(f"{k}: other scores than in results.json")
    models = sorted({e["model_key"] for k, e in all_.items() if k not in want["expired"]})      # expired attempts are in the draw, not in the ranking
    counts = {}
    for m in models:
        own = sorted((k for k in all_ if all_[k]["model_key"] == m), key=lambda k: statistics.mean(points[k]))
        counts[m] = own[(len(own) - 1) // 2]                                        # the middle attempt counts
    if counts != want["counts"]: wrong.append(f"another attempt counts: {counts}")
    rank = sorted(want["ranking"], key=lambda m: -statistics.mean(points[counts[m]]))
    if rank != want["ranking"]: wrong.append(f"another ranking: {rank}")
    for m in rank:
        if round(2 * statistics.stdev(points[counts[m]]) / SIEGES ** .5, 6) != want["margin"][m]: wrong.append(f"{m}: another margin")
    for a, b in itertools.combinations(rank, 2):
        if verdict(points[counts[a]], points[counts[b]], a, b) != want["pairs"].get(f"{a}-{b}"): wrong.append(f"{a} against {b}: another result")
    coins, forts = fort.REGELS["budget"], {m: fort.lees_bestand(CONTEST / "entries" / counts[m] / "fort.json") for m in rank}; w = want["what_if"]      # a design is (blocks, coins spent)
    tests = dict(no_repairs=lambda f: (f[0], coins), no_repairs_four_floors=lambda f: ([b for b in f[0] if b[0][2] < 4], coins), same_repairs=lambda f: (f[0], coins - w["same_repair_coins"]))
    for name, change in tests.items():
        for m in rank:
            got = round(statistics.mean(fort.scores(change(forts[m]), seeds)), 2)
            if got != w[name][m]: wrong.append(f"{name}: {m} gets {got}")
    for m in rank:
        k = counts[m]; print(f"  {all_[k]['model_name']:18s} {statistics.mean(points[k]):6.2f} waves   entry {k}, {all_[k]['cost']} coins")
    if wrong: print("\nNOT THE SAME:"); [print("  -", w) for w in wrong]; sys.exit(1)
    print("\nSame as results.json, down to every single siege.")


if __name__ == "__main__": main()
