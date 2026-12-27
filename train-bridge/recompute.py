#!/usr/bin/env python3
"""Recompute the train bridge contest from the handed-in files and compare it with results.json.

    python3 recompute.py              needs Python 3.9 or newer, nothing else; takes a few minutes at most
    python3 recompute.py --quick      only the fifteen bridges that were handed in, not the tests during the attempts

Checks, in this order:
  1. the task text is the one the judge's own rules give, and every attempt got exactly this text and this judge (SHA-256)
  2. every bridge.json is the file that was handed in (SHA-256)
  3. the score of every bridge, by driving the train over it again
  4. the attempt that counts, the ranking, and the number for the draw by lot
  5. every test during the attempts: how many there were, and the same design gives the same score, coins and breaks again
  6. the bridge of our search program: tons, coins, and the number of bridges it calculated; and the bridge of its longer run, if there is one
  7. the names in results.json and in the entries
  8. the table in README.md, the tons of the search program next to it, and rules.json
Not checked, because only we have the logs: times, notes and decisions in entry.json, everything in void/, and the other sentences in README.md.
Exit code 0 means everything on this list is the same. Anything else prints what differs and exits with 1."""
import hashlib, json, multiprocessing, pathlib, re, sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "judge")); sys.dont_write_bytecode = True
import bridge, task, uitslag                                                       # byte for byte the files that ran; "uitslag" is Dutch for result


def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def same(a): return json.loads(json.dumps(a))


def judge(raw): return uitslag.judge(raw)


def test(job):
    name, i, raw, want = job; design, b = bridge.load(raw); tons, lines = bridge.report(design, b); got = [tons, design.cost, lines]
    return None if same(got) == want else f"{name}, test {i}: {got} here, {want} in the contest"


def main():
    wrong = []; want = json.loads((HERE / "results.json").read_text(encoding="utf-8")); E = {p.parent.name: json.loads(p.read_text(encoding="utf-8")) for p in sorted(HERE.glob("entries/*/entry.json"))}
    if (HERE / "task.md").read_text(encoding="utf-8") != task.text(): wrong.append("task.md is not the text that the rules of the judge give")
    text, rules = sha(HERE / "task.md"), sha(HERE / "judge/bridge.py"); raws = {}
    for k, e in E.items():
        if e["task_sha256"] != text: wrong.append(f"{k}: played with another task text")
        if e["judge_sha256"] != rules: wrong.append(f"{k}: played with another judge")
        f = HERE / "entries" / k / "bridge.json"; raws[k] = f.read_bytes() if f.exists() else b""
        if e["bridge_sha256"] != (hashlib.sha256(raws[k]).hexdigest() if f.exists() or any(x["file"] == "bridge.json" for x in e["left_out"]) else None): wrong.append(f"{k}: bridge.json is not the file that was handed in")
    if sorted(E) != sorted(f"{c}-{n}" for c in uitslag.CODES for n in (1, 2, 3)): sys.exit("the folder entries does not hold the fifteen attempts")
    print(f"{len(E)} bridges, one train each ...", flush=True)
    with multiprocessing.Pool() as pool:
        res = dict(zip(raws, pool.map(judge, raws.values())))
        for k, e in E.items():
            if (e.get("decision") or {}).get("invalid"): res[k] = {"tons": 0, "cost": None, "valid": False, "why": uitslag.outside(e["decision"])}
        for k in E:
            if res[k] != want["attempts"][k]: wrong.append(f"{k}: {res[k]} here, {want['attempts'][k]} in results.json")
        lot = uitslag.lot(raws); all_ = {c: [res[f"{c}-{n}"] for n in (1, 2, 3)] for c in uitslag.CODES}; rank = uitslag.ranking(all_, lot)
        for k, e in E.items():
            if e["model_name"] != want["names"].get(k[:-2]): wrong.append(f"{k}: another name in results.json")
            if len(e["tests"]) != want["tests"].get(k): wrong.append(f"{k}: {len(e['tests'])} tests here, {want['tests'].get(k)} in results.json")
        if {c: uitslag.draw(lot, c) for c in uitslag.CODES} != want["draw"]: wrong.append("another draw by lot")
        if lot != want["lot"]: wrong.append("another number for the draw by lot")
        if {c: uitslag.counting(all_[c]) + 1 for c in uitslag.CODES} != want["counts"]: wrong.append("another attempt counts")
        if same(rank) != want["ranking"]: wrong.append(f"another ranking: {rank}")
        if "--quick" not in sys.argv:
            jobs = [(k, i, json.dumps(t["bridge"]).encode(), [t["score"], t["cost"], t["broke"]]) for k, e in E.items() for i, t in enumerate(e["tests"], 1)]; print(f"{len(jobs)} tests ...", flush=True)
            wrong += [x for x in pool.imap_unordered(test, jobs) if x]
    s = HERE / "search/best.json"
    if s.exists():
        n = json.loads((HERE / "search/result.json").read_text(encoding="utf-8")); j = uitslag.judge(s.read_bytes()); got, per = j["tons"], n["per_start"]; print(f"\nOur search program: {got} tons")
        if (got, j["cost"]) != (n["tons"], n["coins"]): wrong.append(f"search program: {got} tons and {j['cost']} coins here, {n['tons']} and {n['coins']} in search/result.json")
        if n["bridges_calculated"] != sum(p["bridges_calculated"] for p in per.values()) or n["tons"] != max(p["tons"] for p in per.values()): wrong.append("search/result.json does not add up")
    s2 = HERE / "search/best-longer-run.json"; page = (HERE / "README.md").read_text(encoding="utf-8")
    if s2.exists():
        n = json.loads((HERE / "search/result-longer-run.json").read_text(encoding="utf-8")); j = uitslag.judge(s2.read_bytes()); print(f"Its longer run: {j['tons']} tons")
        if (j["tons"], j["cost"]) != (n["tons"], n["coins"]) or n["tons"] != max(p["tons"] for p in n["per_search"].values() if p) or n["searches"] != len(n["per_search"]): wrong.append(f"longer run: {j['tons']} tons and {j['cost']} coins here, {n['tons']} and {n['coins']} in search/result-longer-run.json")
        if f"Its best bridge carries {j['tons']} tons for {j['cost']:g} coins" not in page: wrong.append("the longer run in README.md")
    if json.loads((HERE / "rules.json").read_text(encoding="utf-8")) != same(bridge.RULES): wrong.append("rules.json does not hold the rules of the judge")
    rows = [[x.strip().strip("*") for x in r.strip("| ").split("|")] for r in page.splitlines() if r[:3] in ("| 1", "| 2", "| 3", "| 4", "| 5")]
    mine = [[str(i), E[f"{c}-{n}"]["model_name"], f"{tons}", f"{coins:g}", ", ".join(f"{a['tons']}" + ("" if a["valid"] else " (invalid)") for a in all_[c])] for i, (c, n, tons, coins, _) in enumerate(rank, 1)]
    if [r[:2] + r[-3:] for r in rows] != mine: wrong.append("the table in README.md")
    if s.exists() and not all(int(x.replace(",", "")) == got for x in re.findall(r"\*\*([\d,]+) tons\*\*", page)): wrong.append("the tons of the search program in README.md")
    print()
    for i, (c, n, tons, coins, _) in enumerate(rank, 1): print(f"  {i}. {E[f'{c}-{n}']['model_name']:20s} {tons:5d} tons   {coins:6.1f} coins   attempt {n}, all three: {', '.join(str(a['tons']) for a in all_[c])}")
    if wrong: print("\nNOT THE SAME:"); [print("  -", w) for w in wrong]; sys.exit(1)
    print("\nSame as results.json.")


if __name__ == "__main__": main()
