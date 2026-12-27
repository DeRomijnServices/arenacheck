#!/usr/bin/env python3
"""uitslag.py: which attempt counts and who ranks where, exactly as the frozen task says. 

    uitslag.py <folder with the fifteen attempts>      the only official way: it judges every bridge itself, makes the lot number itself, and refuses if an attempt is missing
    uitslag.py                                                       self-test

The folder holds one folder per attempt, named <code>-<number>: fable-1 to opus-3. In it: inzending.json (the log of the attempt, written when it has ended) and bridge.json (the entry).
A void attempt is moved to another folder with its log, and only its replacement gets the same number.
If the log shows anything unusual (the tool stopped with an error, a background task the model never heard from, a command that may reach outside), there is no result until besluit.json says that the attempt counts, why, and who decided. That decision is made from times, messages and commands, not from scores. The task also says what happens when a model uses something from outside: void the first time, invalid the second time; shared memory with a name is invalid at once. A model that joins later is ranked with the same lot number; it is never calculated again."""
import hashlib, json, pathlib, sys
import bridge
from bridge import RULES
REFEREES = ("gpt-referee", "claude-referee")                                                       # both vote on every decision and both sign for the times
CODES = ("fable", "gemini", "gpt", "kimi", "opus")                                                # the names used in the draw, fixed in advance

def coins(a): return round(a["cost"], 1) if a["valid"] else float(RULES["budget"])                 # an invalid attempt counts as the full budget, so it never helps in a tie
def tons(a): return a["tons"] if a["valid"] else 0
def order(a, i): return (0 if a["valid"] else 1, -tons(a), coins(a), i)                            # an invalid attempt always comes last
def lot(entries):
    """The number for the draw. entries: {"fable-1": the bytes of bridge.json, ...}, all fifteen; no file at all counts as zero bytes. One line per attempt, in alphabetical order: name, space, sha256 of the bytes, newline.
    The number is the sha256 of those fifteen lines. Nobody can know it before the last entry is in, and anyone can calculate it afterwards. Two attempts with the same file both keep their own line."""
    want = sorted(f"{c}-{n}" for c in CODES for n in (1, 2, 3)); assert sorted(entries) == want, f"the draw needs exactly these attempts: {want}"
    return hashlib.sha256("".join(f"{k} {hashlib.sha256(entries[k]).hexdigest()}\n" for k in want).encode()).hexdigest()
def draw(number, code): return hashlib.sha256(f"{number} {code}".encode()).hexdigest()             # lowest number first
def counting(attempts):
    """number (0, 1 or 2) of the attempt that counts: sorted from high to low, the second one"""
    assert len(attempts) == 3, "three attempts per model"; return sorted(range(3), key=lambda i: order(attempts[i], i))[1]
def ranking(all_, number):
    """[(model, attempt, tons, cost, what decided the place above the next one)]"""
    def key(m):
        a = all_[m]; c = a[counting(a)]
        return (-tons(c), coins(c), 0 if c["valid"] else 1, -sum(map(tons, a)), round(sum(map(coins, a)), 1), draw(number, m))
    names, out = sorted(all_, key=key), []
    for i, m in enumerate(names):
        c = counting(all_[m]); a = all_[m][c]; k = key(m); n = key(names[i + 1]) if i + 1 < len(names) else None
        out.append((m, c + 1, tons(a), coins(a), None if n is None else ["tons", "coins", "valid", "total tons", "total coins", "lot"][next(j for j in range(6) if k[j] != n[j])]))
    return out

def judge(data):
    """the score of one entry, from its bytes, exactly like the test button"""
    try: design, b = bridge.load(data)
    except bridge.Invalid as e: return {"tons": 0, "cost": None, "valid": False, "why": str(e)}
    return {"tons": b.run(), "cost": design.cost, "valid": True}
def fingerprints(d): return {f"{c}-{n}": hashlib.sha256((pathlib.Path(d) / f"{c}-{n}" / "inzending.json").read_bytes()).hexdigest() for c in CODES for n in (1, 2, 3)}      # the signature for the times holds for these logs only; a replaced attempt needs a new one
FAMILY = {"gpt-referee": ("gpt",), "claude-referee": ("fable", "opus")}                             # about a model of its own family a referee votes too, but then the vote of the other referee decides
def verdict(code, q, log={}):
    """What the votes in a decision come to: "telt" (counts), "buiten" (used something from outside), "vervalt" (void) or "traag" (too slow). One vote decides about a model of the family of the other referee. About the other models the two must agree.
    The owner of the channel decides when they do not, and also when they point at a command in which our scan sees nothing from outside. Two things only count with three votes for it: a model that wrote in its own log, so that the attempt looks slow, and a tool of the model itself that left the folder (paden_buiten in the log); there one vote for outside is enough."""
    v = dict(str(b).split(": ", 1) for b in q["by"] if ": " in str(b)); free = {v.get(r) for r in REFEREES if code not in FAMILY[r]}; owner = v.get("eigenaar"); one = next(iter(free)) if len(free) == 1 else owner
    left = any(not refused for *_, refused in log.get("paden_buiten") or [])
    if left or q.get("wrote_in_log"): return "telt" if [v.get(r) for r in (*REFEREES, "eigenaar")] == ["telt"] * 3 else "buiten" if left and "buiten" in v.values() else None
    return owner if one == "buiten" and owner and not q.get("command", {}).get("found_by_scan") else one
def outside(q): return "used something from outside the folder: " + ("shared memory with a name, which the task forbids" if q.get("shared_memory") else "for the second time")      # why a decision makes an attempt invalid
def signed(q): return bool(q.get("why")) and isinstance(q.get("by"), list) and all(any(str(b).split(":")[0] == r for b in q["by"]) for r in REFEREES)      # a reason, and the votes of both referees
LOCKED = ("opdracht.md", "bridge-bevroren.py", "uitslag-bevroren.py", "search-bevroren.c", "rules-bevroren.txt", "zoek20-bevroren.sh", "scheidsrechters-bevroren.md", "tekst-bij-start.sha256", "keten-bij-start.json")      # what was locked before the first attempt that counts, listed with its hashes in bevroren.sha256
def chains(w):
    """Every version of the code around the attempts that was allowed: the locked one, and each repair that both referees signed, oldest first."""
    f = pathlib.Path(w) / "keten-wijzigingen.json"; extra = json.loads(f.read_text()) if f.exists() else []
    for q in extra:                                                                # they sign the difference itself, by its hash, not only a reason
        f = pathlib.Path(w) / pathlib.Path(str(q.get("diff"))).name; h = hashlib.sha256(f.read_bytes()).hexdigest() if f.is_file() else ""
        if not signed(q) or not h or h != q.get("diff_sha256") or not all(str(b).endswith(f": goed:{h[:16]}") for b in q["by"] if str(b).split(":")[0] in REFEREES): raise SystemExit("no result: a change of the code around the attempts that the two referees did not sign")
    return [json.loads((pathlib.Path(w) / "keten-bij-start.json").read_text())] + [q["chain"] for q in extra]
def frozen(w):
    """Is everything still what was locked before the first attempt: the task, the judge, this file, and the code around every attempt? Stops if not."""
    import task
    w = pathlib.Path(w); sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest(); stop = lambda why: SystemExit(f"no result: {why}")
    if not (w / "bevroren.sha256").exists(): raise stop("nothing was locked before this contest")
    want = {name: h for h, name in (line.split("  ", 1) for line in (w / "bevroren.sha256").read_text().splitlines())}
    if bad := [n for n in LOCKED if not (w / n).exists() or want.get(n) != sha(w / n)]: raise stop(f"not the locked file any more: {', '.join(bad)}")
    if sha(__file__) != want["uitslag-bevroren.py"] or sha(bridge.__file__) != want["bridge-bevroren.py"] or task.text() != (w / "opdracht.md").read_text(): raise stop("this script, the judge or the task changed after it was locked")
    ok = chains(w)
    for c in CODES:
        for n in (1, 2, 3):
            f = w / "inzendingen" / f"{c}-{n}" / "inzending.json"; log = json.loads(f.read_text()) if f.exists() else {}
            if log.get("motor_sha256") != want["bridge-bevroren.py"] or log.get("opdracht_sha256") != want["opdracht.md"] or log.get("keten") not in ok or log.get("zegel") != sha(w / "bevroren.sha256"): raise stop(f"{c}-{n} was not played with the locked task, judge and code")      # the seal is in every log: locking again after an attempt does not work
def official(folder):
    """{"lot", "draw", "attempts", "counts", "ranking"} from the folder with the fifteen attempts. Stops if one is missing, too many, not finished, changed afterwards, if the judge failed during it, or if something unusual happened and nobody decided about it."""
    d = pathlib.Path(folder); want = sorted(f"{c}-{n}" for c in CODES for n in (1, 2, 3)); have = sorted(p.name for p in d.iterdir() if p.is_dir())
    if have != want: raise SystemExit(f"no result: missing {sorted(set(want) - set(have))}, unknown {sorted(set(have) - set(want))}")
    data, res, logs = {}, {}, {}
    for k in want:
        f, g = d / k / "bridge.json", d / k / "inzending.json"; log = json.loads(g.read_text()) if g.exists() else {}
        if "geldig" not in log or log.get("juryfout") or (log.get("wie"), log.get("nr")) != (k.split("-")[0], int(k[-1])): raise SystemExit(f"no result: the attempt {k} has not ended normally, look at its log first")
        note = ["no check of the log"] if "let_op" not in log else log["let_op"] + ([] if log.get("code") in (0, "tijd om") else [f"stopped with code {log.get('code')}"]); b = d / k / "besluit.json"; q = json.loads(b.read_text()) if b.exists() else None      # 0 = ended by itself, "tijd om" = the twenty minutes were over
        if (note or q is not None) and not (q and q.get("counts") is True and signed(q) and verdict(k.split("-")[0], q, log) == ("buiten" if q.get("invalid") else "telt")): raise SystemExit(f"no result: nobody decided yet about {k}: {'; '.join(note)}")
        logs[k] = log; data[k] = f.read_bytes() if f.exists() else b""; res[k] = judge(data[k])
        if log.get("brug_sha256") != (hashlib.sha256(data[k]).hexdigest() if f.exists() else None) or res[k]["valid"] != log["geldig"]: raise SystemExit(f"no result: the bridge of {k} is not the one from its log")
        if q and q.get("invalid") is True: res[k] = {"tons": 0, "cost": None, "valid": False, "why": outside(q)}      # decided with a reason and a name, like every other decision
    if [k for k, log in logs.items() if not log.get("begin") or not log.get("eind")]: raise SystemExit("no result: an attempt without a begin or an end time")
    times = sorted((log["begin"], log["eind"], k) for k, log in logs.items())                       # "2026-12-24 20:15:00": sorts as text
    for (_, e0, k0), (b1, _, k1) in zip(times, times[1:]):
        if b1 < e0: raise SystemExit(f"no result: {k0} and {k1} ran at the same time")
    c = d / "controle.json"; c = json.loads(c.read_text()) if c.exists() else {}
    if c.get("no_overlap") is not True or not signed(c) or c.get("logs") != fingerprints(d): raise SystemExit("no result: the two referees have not signed yet for exactly these fifteen attempts that no other contestant ran on this computer during one of them")
    number = lot(data); all_ = {c: [res[f"{c}-{n}"] for n in (1, 2, 3)] for c in CODES}
    return {"lot": number, "draw": {c: draw(number, c) for c in CODES}, "attempts": res, "counts": {c: counting(all_[c]) + 1 for c in CODES}, "ranking": ranking(all_, number)}

def final(folder):
    """The one way to see the result: it is first written to uitslag.json, next to the folder with the attempts, and only then shown. From that moment no decision about an attempt is possible. Running it again compares."""
    frozen(pathlib.Path(folder).resolve().parent); out = json.loads(json.dumps(official(folder))); f = pathlib.Path(folder).resolve().parent / "uitslag.json"
    try:
        with open(f, "x") as h: h.write(json.dumps(out, indent=1))
    except FileExistsError:
        if json.loads(f.read_text()) != out: raise SystemExit("no result: it differs from the one that was saved before")
    return out

if __name__ == "__main__":
    if len(sys.argv) > 1:
        out = final(sys.argv[1]); [print(*r) for r in out["ranking"]]; print("lot", out["lot"])
    else:
        A = lambda *q: [{"tons": t, "cost": c, "valid": v} for t, c, v in q]
        assert counting(A((100, 700, True), (300, 700, True), (200, 700, True))) == 2
        assert counting(A((200, 700, True), (200, 600, True), (100, 1, True))) == 0           # 600 first, then 700
        assert counting(A((0, 0, False), (0, 500, True), (50, 700, True))) == 1               # invalid is sorted behind a valid zero
        assert counting(A((200, 700, True), (200, 700, True), (200, 700, True))) == 1
        r = ranking({"a": A((200, 700.04, True),) * 3, "b": A((200, 700.01, True),) * 3, "c": A((200, 699, True),) * 3, "d": A((201, 800, True),) * 3, "e": A((201, 800, True), (202, 800, True), (10, 5, True))}, "x")
        assert [x[0] for x in r][:3] == ["d", "e", "c"] and r[0][4] == "total tons" and r[1][4] == "tons" and r[2][4] == "coins" and r[3][4] == "lot", r
        one = [{"tons": 90, "cost": 700, "valid": True}, {"tons": 0, "cost": 600, "valid": True}]       # the same two attempts; the third is a valid zero or an invalid one
        r = ranking({"valid": one + [{"tons": 0, "cost": 750, "valid": True}], "invalid": one + [{"tons": 0, "cost": None, "valid": False}]}, "x")
        assert r[0][0] == "valid" and r[0][4] == "total coins", r                             # an invalid attempt gives no advantage, and cost None does not crash
        z = {"tons": 0, "cost": 800, "valid": True}; x = {"tons": 0, "cost": None, "valid": False}; r = ranking({"a": [x, x, {"tons": 500, "cost": 700, "valid": True}], "b": [z, z, z]}, "x"); assert [q[0] for q in r] == ["b", "a"] and r[0][4] == "valid", r      # an invalid attempt also stays behind a valid zero of another model
        import tempfile, shutil
        def refuses(f, *q):
            try: f(*q)
            except (SystemExit, AssertionError): return True
        t = pathlib.Path(tempfile.mkdtemp()); beams = [[f"T{i}", "p", "steel"] for i in (5, 6, 7)] + [["L2", "p", "steel"], ["R2", "p", "steel"]]
        def put(k, raw, resign=True, **q): (t / k).mkdir(exist_ok=True); (t / k / "bridge.json").write_bytes(raw); (t / k / "inzending.json").write_text(json.dumps(dict(wie=k[:-2], nr=int(k[-1]), geldig=judge(raw)["valid"], juryfout=[], code=0, let_op=[], begin=f"2026-01-{CODES.index(k[:-2]) + 1:02d} {10 + int(k[-1])}:00:00", eind=f"2026-01-{CODES.index(k[:-2]) + 1:02d} {10 + int(k[-1])}:20:00", brug_sha256=hashlib.sha256(raw).hexdigest()) | q)); resign and (t / "controle.json").exists() and sign()
        raw = json.dumps({"joints": {"p": [24, -6]}, "beams": beams}).encode()
        for c in CODES: [put(f"{c}-{n}", raw) for n in (1, 2, 3)]
        assert refuses(official, t); by = list(REFEREES); vote = lambda *v: [f"{r}: {x}" for r, x in zip((*REFEREES, "eigenaar"), v)]; yes = vote("telt", "telt"); V = lambda code, *v, **q: verdict(code, dict(by=vote(*v)) | q)
        assert [V(c, "telt", "vervalt") for c in CODES] == ["telt", None, "vervalt", None, "telt"] and [V(c, "vervalt", "telt", "telt") for c in CODES] == ["vervalt", "telt", "telt", "telt", "vervalt"]      # the vote of the other family decides, and the owner only where the two may differ
        assert V("gpt", "telt", "buiten", "telt") == "telt" and V("gpt", "telt", "buiten", "telt", command=dict(found_by_scan=True)) == "buiten" and V("kimi", "buiten", "buiten") == "buiten"      # nothing from outside in that command: the owner decides
        assert V("gemini", "telt", "telt", "telt", wrote_in_log=True) == "telt" and V("gemini", "telt", "telt", wrote_in_log=True) is None and V("gemini", "traag", "telt", "telt", wrote_in_log=True) is None
        def sign(**q): (t / "controle.json").write_text(json.dumps(dict(no_overlap=True, by=by, why="x", logs=fingerprints(t)) | q))
        sign(by=by[:1]); assert refuses(official, t); sign(by=["a", "b"]); assert refuses(official, t); sign(logs={}); assert refuses(official, t); sign()      # both referees, for exactly these logs
        o = official(t); assert [r[0] for r in o["ranking"]] == sorted(CODES, key=lambda c: o["draw"][c]) and all(r[4] == "lot" for r in o["ranking"][:4]), o["ranking"]      # a complete tie: only the lot decides
        put("kimi-2", raw + b" ", resign=False); assert refuses(official, t); sign(); o2 = official(t); assert o2["lot"] != o["lot"]                       # one byte in one entry gives another number
        order_ = {tuple(sorted(CODES, key=lambda c: draw(str(i), c))) for i in range(4000)}; first = [sum(min(CODES, key=lambda c: draw(str(i), c)) == q for i in range(5000)) for q in CODES]; assert len(order_) == 120 and all(850 < f < 1150 for f in first), first      # every model wins the draw one time in five
        put("kimi-2", raw, brug_sha256="0"); assert refuses(official, t); put("kimi-2", raw, juryfout=["x"]); assert refuses(official, t); put("kimi-2", raw); put("opus-4", raw); assert refuses(official, t); shutil.rmtree(t / "opus-4")
        put("gpt-2", b""); o3 = official(t); assert o3["attempts"]["gpt-2"] == {"tons": 0, "cost": None, "valid": False, "why": "there is no bridge.json, or it is empty"}, o3["attempts"]["gpt-2"]      # an empty file is an invalid entry, not a stop
        put("gpt-2", b"", brug_sha256=None); (t / "gpt-2/bridge.json").unlink(); assert official(t)["lot"] == o3["lot"]; put("gpt-2", raw)      # no file at all: the same entry, the same number
        for q in (dict(code=1), dict(let_op=["x"]), dict(code=1, let_op=["x"])):                       # something unusual: no result without a decision, and a decision needs a reason and a name
            put("gpt-2", raw, **q); assert refuses(official, t); f = t / "gpt-2/besluit.json"; f.write_text(json.dumps(dict(counts=True))); assert refuses(official, t); f.write_text(json.dumps(dict(counts=False, why="x", by=by))); assert refuses(official, t)
            f.write_text(json.dumps(dict(counts=True, why="x", by=by))); assert refuses(official, t); f.write_text(json.dumps(dict(counts=True, why="x", by=yes))); assert official(t)["lot"] == o["lot"]; f.unlink()      # names without a vote are not enough
        good = json.dumps({"joints": {}, "beams": [[f"T{i}", f"{'L' if i < 6 else 'R'}{k}", "wood"] for i in range(1, 12) for k in (1, 2)]}).encode(); assert judge(good)["valid"]
        put("gpt-2", good, let_op=["x"]); f = t / "gpt-2/besluit.json"; f.write_text(json.dumps(dict(counts=True, why="x", by=yes))); a = official(t); assert a["attempts"]["gpt-2"]["valid"]
        f.write_text(json.dumps(dict(counts=True, invalid=True, why="x", by=yes))); assert refuses(official, t); f.write_text(json.dumps(dict(counts=True, invalid=True, why="x", by=vote("buiten", "buiten"), command=dict(found_by_scan=True)))); c = official(t); assert not c["attempts"]["gpt-2"]["valid"] and "outside" in c["attempts"]["gpt-2"]["why"] and c["lot"] == a["lot"] and "second" in c["attempts"]["gpt-2"]["why"]; f.write_text(json.dumps(dict(counts=True, invalid=True, shared_memory=True, why="x", by=vote("buiten", "buiten"), command=dict(found_by_scan=True)))); assert "shared memory" in official(t)["attempts"]["gpt-2"]["why"]; f.unlink(); put("gpt-2", raw)      # the second time from outside: invalid, and its bytes still count for the draw
        put("gpt-2", raw, let_op=["x"], paden_buiten=[["Read", "/etc/hosts", False]])      # its own reading tool left the folder: only three votes let it count (REVIEW-GPT-3, point 5)
        for v, w_ in ((("buiten", "telt"), 0), (("telt", "telt"), 0), (("telt", "buiten", "telt"), 0), (("telt", "telt", "telt"), 1)): f.write_text(json.dumps(dict(counts=True, why="x", by=vote(*v)))); assert bool(refuses(official, t)) != bool(w_), v
        f.unlink(); put("gpt-2", raw)
        f = t / "gpt-2/besluit.json"; f.write_text(json.dumps(dict(counts=True, invalid=True, why="x", by=["someone"]))); assert refuses(official, t); f.unlink()      # a decision always needs both votes, also when the log showed nothing
        put("gpt-2", raw, begin="2026-01-03 11:10:00"); assert refuses(official, t); put("gpt-2", raw)      # inside gpt-1
        put("gpt-2", raw, code="tijd om"); assert official(t)["lot"] == o["lot"]; put("gpt-2", raw); l = json.loads((t / "gpt-2/inzending.json").read_text()); del l["let_op"]; (t / "gpt-2/inzending.json").write_text(json.dumps(l)); sign(); assert refuses(official, t); put("gpt-2", raw)
        t2 = t / "x/inzendingen"; shutil.copytree(t, t2, ignore=shutil.ignore_patterns("x")); assert refuses(final, t2)      # nothing was locked
        import task; x = t2.parent; h = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest(); (x / "opdracht.md").write_text(task.text()); shutil.copy(__file__, x / "uitslag-bevroren.py"); shutil.copy(bridge.__file__, x / "bridge-bevroren.py"); [(x / n).write_text("x") for n in LOCKED[3:8]]; (x / "keten-bij-start.json").write_text('{"a": "1"}')
        def lock(): (x / "bevroren.sha256").write_text("".join(f"{h(x / n)}  {n}\n" for n in LOCKED))
        def chain(k, **q): g = t2 / k / "inzending.json"; g.write_text(json.dumps(json.loads(g.read_text()) | dict(motor_sha256=h(bridge.__file__), opdracht_sha256=h(x / "opdracht.md"), keten={"a": "1"}, zegel=h(x / "bevroren.sha256")) | q))
        def sign2(): (t2 / "controle.json").write_text(json.dumps(dict(no_overlap=True, by=by, why="x", logs=fingerprints(t2))))
        lock(); [chain(f"{c}-{n}") for c in CODES for n in (1, 2, 3)]; sign2(); frozen(x)
        for n in LOCKED: old = (x / n).read_bytes(); (x / n).write_bytes(old + b" "); assert refuses(final, t2), n; (x / n).write_bytes(old)      # one byte in one locked file
        old = (x / "uitslag-bevroren.py").read_bytes(); (x / "uitslag-bevroren.py").write_bytes(old + b" "); lock(); assert refuses(final, t2); (x / "uitslag-bevroren.py").write_bytes(old); lock()      # this script is another one than the locked one
        for q in (dict(keten={"a": "2"}), dict(motor_sha256="0"), dict(opdracht_sha256="0")): chain("opus-3", **q); sign2(); assert refuses(final, t2), q
        chain("opus-3", keten={"a": "2"}); sign2(); g = x / "keten-wijzigingen.json"; (x / "d.diff").write_text("d"); new = dict(chain={"a": "2"}, why="x", diff="d.diff", diff_sha256=h(x / "d.diff"), by=[f"{r}: goed:{h(x / 'd.diff')[:16]}" for r in REFEREES]); g.write_text(json.dumps([new | dict(by=new["by"][:1])])); assert refuses(final, t2); g.write_text(json.dumps([new | dict(by=[f"{r}: nee" for r in REFEREES])])); assert refuses(final, t2); g.write_text(json.dumps([new])); frozen(x)      # a repair counts only when both signed it
        a = final(t2); f = t / "x/uitslag.json"; assert json.loads(f.read_text()) == a == final(t2); f.write_text("{}"); assert refuses(final, t2); shutil.rmtree(t / "x")      # saved before it is shown, never overwritten, and running it again compares
        shutil.rmtree(t / "gpt-3"); assert refuses(official, t); shutil.rmtree(t)                        # no result with fourteen attempts
        print("ok   the middle attempt, the order and the draw follow the task")
