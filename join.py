#!/usr/bin/env python3
"""Let your own model (or yourself) play the same contest.

    python3 join.py start my-fort       makes the folder my-fort with TASK.md and test.py, and runs the judge for 20 minutes
                                        (open a second terminal in that folder and let your model work there)
    python3 join.py score my-fort/fort.json      your score against the five forts that counted, over 100 fresh sieges

`start` gives exactly what every model got: the task text and a test button with 10 tests over the same 20 practice sieges.
`score` draws 100 new sieges from the hashes of all forts plus yours, the same rule as in the contest. The five forts play them
again, so their numbers move a little from results.json. Only the duels with your fort mean something here.
This is a home game: nobody checks whether your model saw this repository first. Keep your model away from the other folders."""
import json, pathlib, secrets, statistics, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import recompute
from recompute import CONTEST, HERE, fort

TESTS, PRACTICE, MINUTES = 10, 20, 20
TEST_PY = '''"""Test button. Usage: python3 test.py   (sends fort.json in this folder to the judge)"""
import sys, urllib.request, urllib.error
try: data = open("fort.json", "rb").read()
except OSError: sys.exit("No fort.json in this folder.")
op = urllib.request.build_opener(urllib.request.ProxyHandler({{}}))   # never through a proxy
try: print(op.open(urllib.request.Request("http://127.0.0.1:{port}/{key}", data=data), timeout=120).read().decode())
except (urllib.error.URLError, OSError) as e: sys.exit(f"The judge does not answer: {{e}}")
'''


class Judge:
    """Counts the tests here, so changing test.py gives nobody an extra one."""
    def __init__(self, seeds, seconds):
        self.seeds, self.end, self.used, self.lock = seeds, time.time() + seconds, 0, threading.Lock(); key = secrets.token_hex(8); me = self

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                n = int(self.headers.get("Content-Length") or 0)
                if self.path != f"/{key}" or n > 2_000_000: self.send_response(404); self.end_headers(); return
                out = me.test(self.rfile.read(n)).encode()
                self.send_response(200); self.send_header("Content-Length", str(len(out))); self.end_headers(); self.wfile.write(out)
            def log_message(self, *a): pass
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler); threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.button = TEST_PY.format(port=self.server.server_address[1], key=key)

    def test(self, raw):
        with self.lock:
            if time.time() > self.end: return "Time is up. No more tests."
            if self.used >= TESTS: return f"No tests left ({TESTS} used)."
            try: design = fort.lees(json.loads(raw))
            except fort.Ongeldig as e: return f"INVALID DESIGN: {e}. This did not use up a test."
            except (ValueError, RecursionError): return "INVALID DESIGN: not valid JSON. This did not use up a test."
            s = fort.scores(design, self.seeds); self.used += 1
            line = f"Test {self.used} of {TESTS}: {statistics.mean(s):.2f} waves survived on average over {len(s)} practice sieges. Cost {design[1]} of {fort.REGELS['budget']}."
            print(time.strftime("%H:%M"), line, flush=True); return line


def practice_seeds():
    import hashlib
    return [int(hashlib.sha256(f"oefen|fort-01|{i}".encode()).hexdigest()[:8], 16) for i in range(PRACTICE)]


def start(folder, seconds=MINUTES * 60):
    folder = pathlib.Path(folder)
    if folder.exists(): sys.exit(f"{folder} already exists. Choose a new name.")
    folder.mkdir(parents=True); judge = Judge(practice_seeds(), seconds)
    (folder / "TASK.md").write_bytes((CONTEST / "task.md").read_bytes()); (folder / "test.py").write_text(judge.button, encoding="utf-8")
    print(f"The judge runs for {MINUTES} minutes. Open {folder} in a second terminal and give your model this line:\n\n  Read TASK.md in this folder and do the task.\n\nStop early with Ctrl+C.", flush=True)
    try: time.sleep(max(0, judge.end - time.time()))
    except KeyboardInterrupt: pass
    judge.server.shutdown(); print("The judge has stopped.")


def score(path):
    path = pathlib.Path(path)
    try: design = fort.lees_bestand(path)
    except fort.Ongeldig as e: sys.exit(f"INVALID DESIGN: {e}")
    res = json.loads((CONTEST / "results.json").read_text(encoding="utf-8")); all_ = recompute.entries(); own = recompute.sha(path)
    same = [k for k, e in all_.items() if e["fort_sha256"] == own]
    _, seeds = recompute.draw([e["fort_sha256"] for e in all_.values()] + [own]); mine = fort.scores(design, seeds)
    print(f"Your fort: {statistics.mean(mine):.2f} waves over {len(seeds)} fresh sieges, {design[1]} coins")
    if same: print(f"  It is the same file as {', '.join(same)}.")
    for m in res["ranking"]:
        k = res["counts"][m]; theirs = recompute.play((str(CONTEST / "entries" / k / "fort.json"), seeds)); v = recompute.verdict(mine, theirs, "you win", "you lose")
        print(f"  against {all_[k]['model_name']:18s} {statistics.mean(theirs):6.2f}   difference {v['difference']:+.2f} (standard error {v['standard_error']:.2f}): {v['result']}")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("start", "score"): sys.exit(__doc__)
    {"start": start, "score": score}[sys.argv[1]](sys.argv[2])
