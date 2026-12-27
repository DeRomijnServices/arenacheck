#!/usr/bin/env python3
"""Let your own model (or yourself) build a bridge in the same contest.

    python3 join.py start my-bridge                  makes the folder my-bridge with TASK.md and test.py, and runs the judge for 20 minutes
                                                     (open a second terminal in that folder and let your model work there)
    python3 join.py score my-bridge/bridge.json      how heavy a train it carries, what broke, and where it would have ended

`start` gives exactly what every model got: the same text and the same test button with 10 tests. There is no luck in this contest,
so the score you get here is the score you would have had. It is a home game: nobody checks whether your model saw this page first."""
import json, os, pathlib, re, sys, time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "judge")); sys.dont_write_bytecode = True
import bridge, task

TEST_PY = """\"\"\"Test button. Usage: python3 test.py   (sends bridge.json in this folder to the judge)\"\"\"
import os, pathlib, secrets, sys, time
design = pathlib.Path("bridge.json")
try: data = design.read_bytes()
except OSError: sys.exit("No bridge.json in this folder.")
if design.is_symlink() or design.stat().st_nlink > 1: sys.exit("INVALID DESIGN: bridge.json must be a normal file, not a link. This did not use up a test.")
key = secrets.token_hex(12)
tmp = pathlib.Path(".tmp-" + key)
reply = pathlib.Path(".reply-" + key)
tmp.write_bytes(data)
os.replace(tmp, ".test-" + key)
end = time.monotonic() + 120
while time.monotonic() < end:
    if reply.exists():
        print(reply.read_text())
        reply.unlink()
        break
    time.sleep(.025)
else: sys.exit("The judge does not answer.")
"""


def answer(raw, used):
    """What the test button says. Returns (text, tests used)."""
    if used >= task.TESTS: return f"No tests left ({used} used).", used
    try: design, b = bridge.load(raw)
    except bridge.Invalid as e: return f"INVALID DESIGN: {e}. This did not use up a test.", used
    tons, lines = bridge.report(design, b); used += 1
    return "\n".join([f"Test {used} of {task.TESTS}: score {tons}. Cost {design.cost:g} of {bridge.RULES['budget']}."] + lines), used


def start(folder, seconds=task.MINUTES * 60):
    d = pathlib.Path(folder)
    if d.exists(): sys.exit(f"{d} is already there; choose another name")
    d.mkdir(parents=True); (d / "TASK.md").write_bytes((HERE / "task.md").read_bytes()); (d / "test.py").write_text(TEST_PY, encoding="utf-8")
    end, used = time.time() + seconds, 0; print(f"{d} is ready. The {task.MINUTES} minutes start now. Stop with ctrl-c.", flush=True)
    try:
        while time.time() < end:
            for f in d.iterdir():
                if not re.fullmatch(r"\.test-[a-f0-9]{24}", f.name): continue
                raw = f.read_bytes(); f.unlink(); text, used = answer(raw, used); out = d / (".out-" + f.name[6:]); out.write_text(text, encoding="utf-8"); os.replace(out, d / (".reply-" + f.name[6:])); print(time.strftime("%H:%M"), text.split("\n")[0], flush=True)
            time.sleep(.05)
    except KeyboardInterrupt: pass
    print("Done." if time.time() < end else "Time is up."); f = d / "bridge.json"
    if f.exists(): score(f)


def score(path):
    try: raw = pathlib.Path(path).read_bytes()
    except OSError: sys.exit(f"{path} is not there")
    try: design, b = bridge.load(raw)
    except bridge.Invalid as e: sys.exit(f"INVALID DESIGN: {e}")
    tons, lines = bridge.report(design, b); [print("  " + x) for x in lines]; print(f"\nYour bridge: {tons} tons, {design.cost:g} coins")
    R = json.loads((HERE / "results.json").read_text(encoding="utf-8")); names = R["names"]; rows = [(-t, c, names[m]) for m, _, t, c, _ in R["ranking"]] + [(-tons, design.cost, "your bridge")]
    if (HERE / "search/result.json").exists(): s = json.loads((HERE / "search/result.json").read_text(encoding="utf-8")); rows.append((-s["tons"], s["coins"], "our search program"))
    for t, c, n in sorted(rows): print(f"  {-t:5d} tons  {c:6.1f} coins  {n}")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("start", "score"): sys.exit(__doc__)
    {"start": start, "score": score}[sys.argv[1]](sys.argv[2])
