#!/usr/bin/env python3
"""Recompute contest 2 from the handed-in forts and compare it with results.json.

    python3 recompute.py                    the 100 sieges on all 15 forts, plus the first 500 sieges of the deciding round on the five that count
    python3 recompute.py --deciding 5000    the same, with the first 5,000 sieges of the deciding round
    python3 recompute.py --deciding all     the same, with all 100,000 sieges; can take hours

Needs Python 3.9 or newer, nothing else. Checks, in this order:
  1. every entry was made with this exact task text and this exact judge (SHA-256)
  2. every fort.json is the file that was handed in (SHA-256), is valid, costs what entry.json says, and keeps the ground around the core clear
  3. the 100 sieges follow from the hashes of all 15 forts together, so nobody could know them in advance
  4. every score of every siege, every average, lowest and highest score, cost, time and margin, the attempt that counts, the ranking and every pair
  5. the deciding round: was it needed, do its sieges follow from the same hashes, and are none of the first 100 among them
  6. the scores of the five forts in the deciding round, siege by siege, their averages, and the margin between the first two
Exit code 0 means everything is the same. Anything else prints what differs and exits with 1."""
import argparse, hashlib, itertools, json, math, multiprocessing, pathlib, statistics, sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "judge"))
sys.dont_write_bytecode = True
import fort                                                                        # the judge, byte for byte the file that ran

SIEGES = 100
AROUND_THE_CORE = range(9, 15)                                                     # contest 2: at z = 0, x and y may not both be in here (see task.md); the judge doesn't check this


def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()


def number(text): return int(hashlib.sha256(text.encode()).hexdigest()[:8], 16)


def play(job):
    path, seeds = job
    return fort.scores(fort.lees_bestand(path), seeds)


def verdict(a, b, name_a, name_b):
    m, se, u = fort.vergelijk(a, b)
    return dict(difference=round(m, 3), standard_error=round(se, 3), result={"a": name_a, "b": name_b}.get(u, "draw"))


def look(path, entry):
    """What is wrong with this fort, apart from its score."""
    try: blocks, cost = fort.lees_bestand(path)
    except fort.Ongeldig as e: return [f"the judge refuses this fort: {e}"]
    on_ground = sum(z == 0 and x in AROUND_THE_CORE and y in AROUND_THE_CORE for (x, y, z), _ in blocks)
    return [f"{on_ground} block(s) on the ground that must stay clear"] * bool(on_ground) + [f"costs {cost} coins, not {entry['cost']}"] * (cost != entry["cost"])


def deciding(pool, models, counts, seeds):
    """{model: scores} on these sieges, in blocks so every core has work."""
    blocks = [seeds[i:i + 250] for i in range(0, len(seeds), 250)]; jobs = [(str(HERE / "entries" / counts[m] / "fort.json"), b) for m in models for b in blocks]
    done = pool.map(play, jobs, chunksize=1); n = len(blocks)
    return {m: [s for part in done[i * n:(i + 1) * n] for s in part] for i, m in enumerate(models)}


def stop(wrong):
    print("\nNOT THE SAME:")
    for w in wrong: print("  -", w)
    sys.exit(1)


def main():
    a = argparse.ArgumentParser(); a.add_argument("--deciding", default="500"); how = a.parse_args().deciding
    wrong = []; want = json.loads((HERE / "results.json").read_text(encoding="utf-8")); all_ = {p.parent.name: json.loads(p.read_text(encoding="utf-8")) for p in sorted(HERE.glob("entries/*/entry.json"))}
    if sorted(all_) != sorted(want["entries"]): wrong.append("the list of entries is not the list in results.json")
    judge, task = sha(HERE.parent / "judge" / "fort.py"), sha(HERE / "task.md")
    for k, e in all_.items():
        if e["judge_sha256"] != judge: wrong.append(f"{k}: played with another judge")
        if e["task_sha256"] != task: wrong.append(f"{k}: played with another task text")
        if e["fort_sha256"] != sha(HERE / "entries" / k / "fort.json"): wrong.append(f"{k}: fort.json is not the file that was handed in")
        wrong += [f"{k}: {x}" for x in look(HERE / "entries" / k / "fort.json", e)]
    if any("the judge refuses" in x for x in wrong): stop(wrong)
    base = hashlib.sha256("|".join(sorted(e["fort_sha256"] for e in all_.values())).encode()).hexdigest(); seeds = [number(f"{base}|{i}") for i in range(SIEGES)]
    if (base, seeds) != (want["seed_base"], want["seeds"]): wrong.append("the 100 sieges do not follow from the forts")
    d = want["deciding_round"]; n = d["sieges"]; new = [number(f"beslissing|{base}|{i}") for i in range(n)]      # 'beslissing' is Dutch for 'decision'
    if set(new) & set(seeds): wrong.append("a siege of the deciding round is also one of the first 100")
    raw = json.loads((HERE / "deciding-round.json").read_text(encoding="utf-8")); full = how == "all"; m_ = n if full else min(n, int(how))
    with multiprocessing.Pool() as pool:
        print(f"{len(all_)} forts, {SIEGES} sieges each ...", flush=True)
        points = dict(zip(all_, pool.map(play, [(str(HERE / "entries" / k / "fort.json"), seeds) for k in all_])))
        for k, p in points.items():
            mine = dict(mean=round(statistics.mean(p), 4), min=min(p), max=max(p), cost=all_[k]["cost"], seconds=all_[k]["seconds"], waves=p); theirs = want["entries"].get(k, {})
            wrong += [f"{k}: another {'score somewhere' if f == 'waves' else f} than in results.json" for f in mine if mine[f] != theirs.get(f)]
        counts = {}
        for m in sorted({e["model_key"] for e in all_.values()}):
            own = sorted((k for k in all_ if all_[k]["model_key"] == m), key=lambda k: statistics.mean(points[k])); counts[m] = own[(len(own) - 1) // 2]      # the middle attempt counts
        if counts != want["counts"]: wrong.append(f"another attempt counts: {counts}")
        first = sorted(want["ranking_after_100"], key=lambda m: -statistics.mean(points[counts[m]]))
        if first != want["ranking_after_100"]: wrong.append(f"another ranking after 100 sieges: {first}")
        bars = {m: round(2 * statistics.stdev(points[counts[m]]) / SIEGES ** .5, 6) for m in first}
        if bars != want["margin_after_100"]: wrong.append(f"another margin after 100 sieges: {bars}")
        pairs = {}                                                                 # in the order of results.json, also when a changed fort turns two models around
        for x, y in itertools.combinations(first, 2):
            if f"{y}-{x}" in want["pairs"]: x, y = y, x
            pairs[f"{x}-{y}"] = verdict(points[counts[x]], points[counts[y]], x, y)
            if pairs[f"{x}-{y}"] != want["pairs"].get(f"{x}-{y}"): wrong.append(f"{x} against {y}: another result, {pairs[f'{x}-{y}']}")
        if sorted(pairs) != sorted(want["pairs"]): wrong.append("results.json has other pairs")
        tied = [k for x, y in zip(first, first[1:]) for k in (f"{x}-{y}", f"{y}-{x}") if pairs.get(k, {}).get("result") == "draw"]
        if tied != d["because_tied"] or not tied: wrong.append(f"the deciding round was held for {d['because_tied']}, but the neighbours that tie are {tied}")
        if sorted(raw) != sorted(first): wrong.append("deciding-round.json does not have the five forts that count")
        print(f"deciding round: {m_:,} of {n:,} sieges on {len(raw)} forts ...", flush=True)
        got = deciding(pool, sorted(raw), counts, new[:m_])
    for m in raw:
        if got[m] != raw[m][:m_]: wrong.append(f"{m}: other scores than in deciding-round.json")
        if len(raw[m]) != n or round(sum(raw[m]) / n, 5) != d["means"][m]: wrong.append(f"{m}: deciding-round.json does not give the mean in results.json")
    order = sorted(first, key=lambda m: -d["means"][m])
    if order != want["ranking"]: wrong.append(f"another final order: {order}")
    x, y = want["ranking"][:2]; gap = [i - j for i, j in zip(raw[x], raw[y])]; mean = sum(gap) / n; se = math.sqrt(sum((g - mean) ** 2 for g in gap) / (n - 1)) / math.sqrt(n)
    p = d["first_against_second"]; mine = dict(first=x, second=y, difference=round(mean, 5), standard_error=round(se, 6), first_lasted_longer=sum(g > 0 for g in gap), equal=sum(g == 0 for g in gap), second_lasted_longer=sum(g < 0 for g in gap))
    if mine != p: wrong.append(f"another duel in the deciding round: {mine}")
    for m in want["ranking"]: k = counts[m]; print(f"  {all_[k]['model_name']:18s} {d['means'][m]:8.4f} waves in the deciding round, {statistics.mean(points[k]):5.2f} over the first 100   entry {k}, {all_[k]['cost']} coins")
    print(f"\n{x} is ahead of {y} by {mean:.4f} waves; twice the standard error of that gap is {2 * se:.4f}.")
    if wrong: stop(wrong)
    print("\nSame as results.json and deciding-round.json" + (", down to every single siege." if full else f". Of the deciding round, {m_:,} of {n:,} sieges were played again."))


if __name__ == "__main__": main()
