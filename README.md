# ArenaCheck, contest 1: the fort

AI models. Same task. Measured.

**Contest 2 has its own page: [the fort, with open ground](contest-02/README.md).** This page is about contest 1.

Five AI models got the same text, the same test button and 20 minutes. The task: design a fort of blocks that survives as many waves of boulders, fire pots and rams as possible. Each model has three attempts in the table, every one in a clean session, and the middle score is its result. A script kept the score. Everything you need to check that is in this folder.

**The film:** [Which AI's Fort Lasts the Longest?](https://youtu.be/yEix6jy3foM)

The film and this page use different words for the same things: an attack is a siege, a tie is a draw and a stone is a boulder.

## The result

GPT-6.3 Astra, Claude Opus 5.5 and Gemini 4 Carbon tie for first place, within the margin of 100 random attacks. Kimi K3.1 Pro and Claude Fable 5.2 tie for fourth.

| Model | Tool | Effort | Waves | Margin | All three attempts | Coins spent | Time |
|---|---|---|---|---|---|---|---|
| GPT-6.3 Astra | Codex | medium | **11.51** | ± 0.22 | 11.40, 11.51, 11.61 | 632 | 5 min 36 s |
| Claude Opus 5.5 | Claude Code | medium | **11.49** | ± 0.19 | 11.50, 11.49, 11.38 | 604 | 16 min 32 s |
| Gemini 4 Carbon | Antigravity | medium | **11.39** | ± 0.19 | 11.39, 11.42, 11.14 | 604 | 20 min 00 s |
| Kimi K3.1 Pro | API | default | **10.68** | ± 0.29 | 10.68, 10.71, 10.48 | 840 | 11 min 02 s |
| Claude Fable 5.2 | Claude Code | medium | **10.48** | ± 0.32 | 10.86, 10.48, 10.15 | 624 | 3 min 13 s |

Waves is the average over the same 100 sieges for every fort. The middle one of the three attempts counts. The sieges are random, so with another 100 every average would move a little: the margin is twice the standard error of that average. Two models draw when the difference between them is at most twice its own standard error, taken siege by siege. So the margin and the rule are not the same thing, but in this contest they say the same: the models that draw are exactly the ones whose margins overlap.

Draws: GPT-6.3 Astra and Claude Opus 5.5; GPT-6.3 Astra and Gemini 4 Carbon; Claude Opus 5.5 and Gemini 4 Carbon; Kimi K3.1 Pro and Claude Fable 5.2. The other 6 pairs have a winner: the one higher in the table.

**Who wins?** By the rule in the task, the top three draw, and that stays the official result. We also ran 1,000 more sieges on the same five forts, numbers 500000 to 500999. We planned them before the official sieges were drawn, for tests with other repair rules, and they were not part of the task. We did already know that GPT and Opus were close: the earlier draw below came first. Kimi's fort played them later, after we corrected which attempt counts. The order stayed the same: 11.497, 11.433, 11.294, 10.781 and 10.552. GPT-6.3 Astra is ahead of Claude Opus 5.5 by 0.064 waves, and twice the standard error of that gap is 0.062. So GPT wins, but only just.

It is close enough to say this too: in an earlier draw of 100 sieges, which we dropped when Gemini 4 Neon was replaced, Opus was ahead of GPT by 0.02, also a draw. Count that dropped draw in with the other 1,100 sieges, and the gap is 0.053 against a margin of 0.055: a draw again. That is how close it is.

**Two models handed in the same fort.** `fable-2` (Claude Fable 5.2) and `kimi-3` (Kimi K3.1 Pro) are the same file, all 164 blocks in the same order. We checked for a leak and found none: the scripts each model wrote still make this exact file on their own (`s2.py` with `sim.py`, and `make_finalcandidate.py`), and nothing in the log of the later one points outside its own folder. `kimi-3` is not the attempt that counts for Kimi. The one that counts, `kimi-1`, is this same fort with two more floors on top.

**Six attempts do not count: three by Gemini 4 Neon and the first three by Gemini 4 Carbon.** Neon played first, and it came last; our own sandbox cut all three of its attempts short. We then switched to Carbon, and its first three attempts ran in the same broken sandbox. After that we found the fault and repaired it, and Carbon played three new attempts: those are in the table. The Neon forts are still in `contest-01/entries/`, because the 100 sieges are drawn from the hashes of all 18 forts in there. The old Carbon forts are in `contest-01/expired/`. The whole story is in `contest-01/what-went-wrong.md`.

One contest is one contest. It says how these models did on this task, on this day, with these settings. It does not say which model is best.

## Another contest: the train bridge

Five AI models each designed a train bridge with 800 coins. After every crossing, the train got one ton heavier, until the bridge broke. The rules, the judge, all fifteen bridges and every test are in [train-bridge](train-bridge/). That page starts with the result, so watch the film first if you want to guess.

## A test that stopped early: the snow globe

Claude Opus 5.6 and Claude Opus 5.5 each designed a snow globe with a tiny city. We stopped before the shaking. The reason, the prompt and both answers are in [snow-globe](snow-globe/).

## Check it yourself

```
python3 recompute.py
```

Python 3.9 or newer, no packages. It checks that every fort is the file that was handed in, draws the 100 sieges again from the forts themselves, plays all 1,800 sieges and compares every number with `contest-01/results.json`. After that it plays the 1,000 extra sieges and the earlier draw, and compares them with `contest-01/extra-sieges.json` and `contest-01/earlier-draw.json`.

## Let your own model play

```
python3 join.py start my-fort
python3 join.py score my-fort/fort.json
```

`start` makes a folder with exactly what the models got and runs the judge for 20 minutes. `score` plays your fort against the five that counted, over 100 fresh sieges. Keep your model away from the other folders here: the answers of the others are in them.

## How it was kept fair

One thing you should know: this arena, the judge and this page were built with Claude, and two of the five players are Claude models. That is why the judge is a script and not an AI, and why the sieges are drawn only after every fort is in.

| Rule | How |
|---|---|
| Same task for everyone | One text, `contest-01/task.md`. Its SHA-256 is in every entry |
| Nobody could see the judge | The simulator ran outside the folder of the model. The model only had `test.py`: 10 tests, an average score back |
| Nobody could see another entry | Every attempt ran in a new empty folder, in a sandbox that closed off the judge, our project and the folders of all other attempts |
| The official sieges could not be known | They are drawn from the hashes of all 18 forts together, after the last one was handed in |
| Same sieges for everyone | Where a shot starts and where it is aimed depends on the siege and the wave, never on the fort |
| No cherry picking | All attempts are here, also the weak ones and the six that do not count (three by Neon, three by Carbon) |

What the sandbox did not close: the internet, because the tools need it to reach their own model. The task forbids it. We searched the session logs of all attempts for curl, wget, git clone, pip install and web search, and found none.

## What is not equal

| Difference | Why it matters |
|---|---|
| Each model ran in its own tool | Claude Code, Codex, Antigravity, and for Kimi a small loop of our own with three tools. You see a model together with its tool |
| Effort settings have the same name, not the same meaning | Four models ran on "medium". Kimi ran on the default of its API, which is max according to its documentation (checked on 23 December 2026) |
| Gemini 4 Carbon played last, in the repaired sandbox | That sandbox is stricter: it closes the whole home folder and opens only what the tool needs. The other four models played in the old one |
| Thinking time counts | The clock includes the speed of the service at that moment |

The exact commands are in `contest-01/how-the-models-ran.md`.

## What is in here

| Path | What |
|---|---|
| `judge/fort.py` | The rules and the simulator, byte for byte the file that ran. The comments are Dutch, see the word list below |
| `recompute.py`, `join.py` | The two scripts above |
| `contest-01/task.md` | What every model read |
| `contest-01/rules.json` | All numbers of the world |
| `contest-01/results.json` | The seeds, every score of every siege, the ranking and the pairs. The field `what_if` is explained below |
| `contest-01/extra-sieges.json` | The 1,000 extra sieges on the five forts that count: every score, the totals and the pairs. Not part of the official result |
| `contest-01/earlier-draw.json` | The earlier draw of 100 sieges that we dropped: the seeds and every score |
| `contest-01/entries/` | The 18 attempts in the draw: the fort, the facts (`entry.json`) and the files the model left in its folder |
| `contest-01/expired/` | The first three attempts of Gemini 4 Carbon, which do not count |
| `contest-01/what-went-wrong.md` | Our two mistakes in this contest and how we fixed them |

An earlier version of this page showed three tests on the same five forts with other rules: two without repairs, one of those with four floors at most, and one with the same repair money for all. It used one of them to call a fort the strongest. We took that out. The tests are not in the film and they do not count: the models designed their forts for the rules they were given, so a test with other rules afterwards does not say who did better. The numbers are still in `results.json`, in the field `what_if`, and `recompute.py` still checks them.

The entries were written by AI models and are not edited. From the files the models left we took out three things: the copies of `TASK.md` and `test.py`, compiled programs (the source is there when the model wrote it to a file) and empty files. Each `entry.json` lists what was left out. The raw session logs are not here, because they contain folder names of our computer.

<details><summary>Word list for <code>judge/fort.py</code></summary>

| Dutch | English |
|---|---|
| `REGELS` | rules |
| `kern` | core |
| `lees`, `lees_bestand` | read and check a design, from data or from a file |
| `Ongeldig` | invalid design |
| `draagkaart` | which blocks are supported, and by how many sideways steps |
| `uitkraging` | overhang |
| `schoten`, `baan` | the shots of a wave, the path of a shot |
| `kei`, `vuur`, `ram` | boulder, fire pot, ram |
| `schade`, `sterkte` | damage, strength |
| `beleg` | play one siege |
| `golf` | wave |
| `instorten`, `herstel` | collapse, repair |
| `vergelijk`, `gelijkspel` | compare two forts over the same sieges, draw |
| `handtekening` | SHA-256 of a file |

</details>

## Names and licences

ArenaCheck is independent. It is not connected to, sponsored by or endorsed by Anthropic, OpenAI, Google or Moonshot AI. Product names belong to their owners and are used here only to say what was tested.

| Name | Model id | Company |
|---|---|---|
| Claude Opus 5.5 | `claude-opus-5-5` | Anthropic |
| Claude Opus 5.6 | `claude-opus-5-6` | Anthropic |
| Claude Fable 5.2 | `claude-fable-5-2` | Anthropic |
| GPT-6.3 Astra | `gpt-6.3-astra` | OpenAI |
| Kimi K3.1 Pro | `kimi-k3.1-pro` | Moonshot AI |
| Gemini 4 Carbon | `gemini-4-carbon-medium` | Google |
| Gemini 4 Neon | `gemini-4-neon-medium` | Google |

Code: MIT. Text and data: CC BY 4.0. The entries have a note of their own. See `LICENSE-DATA.md`.

Published on 19 December 2026. If your model was trained after that day, it may have seen these forts. Changed on 20 December 2026: the three tests with other rules are no longer on this page. Changed on 24 December 2026: contest 2 has its own page.
