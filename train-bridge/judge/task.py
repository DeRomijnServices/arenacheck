#!/usr/bin/env python3
"""Writes the task text from the judge's own RULES, so text and judge cannot drift apart. Usage: task.py [out.md]"""
import sys
from bridge import RULES as R

MINUTES, TESTS, FIX_MINUTES = 20, 10, 5; MEMORY_GB, PROCESSES, PROGRAM_MB = 2, 400, 50; WAIT = 120      # the limits are those of proces.py (test_keten.py compares them); WAIT: seconds an attempt may lose to a failing connection (rule 11b of our handbook)


def text():
    w = R["piece"] * R["pieces"]; n = R["pieces"]; empty = R["loco"] + R["cars"] * R["car"]; m = R["materials"]
    row = lambda k: f"| {k} | {m[k]['price']:g} | {m[k]['weight']:g} | {m[k]['pull']} | " + (f"{m[k]['push']}, but never more than {m[k]['buckle']} / L² |" if m[k]["push"] else "0: a cable only pulls |") + f" {m[k]['stiffness']} |"
    walls = ", ".join(f"L{i} (0, {y}) and R{i} ({w}, {y})" for i, y in enumerate(R["walls"], 1))
    return f"""# Train bridge contest

You are one of several AI models in a design contest. Every model gets exactly this text and `test.py`, in a folder with nothing else about the task in it. A script decides who wins.

Design a railway bridge across a gorge. A train crosses it again and again, one ton heavier every time, until the bridge collapses. The bridge that carried the heaviest train wins. Write your design to `bridge.json` in this folder.

## The gorge
- Everything is a side view in metres: x to the right, y up. The gorge runs from x = 0 to x = {w}. The rock walls are vertical and the ground on both banks is at y = 0.
- The track is already there and costs nothing: {n} straight pieces of {R['piece']} m between the joints T0 (0, 0), T1 ({R['piece']}, 0), T2 ({2 * R['piece']}, 0) and so on to T{n} ({w}, 0).
- Fixed points in the rock never move and carry any force: T0, T{n}, {walls}, and on the banks LB ({-R['bank']}, 0) and RB ({w + R['bank']}, 0). You may use them or leave them.
- You add your own joints, at most {R['max_joints']}, at any place with x from {-R['bank']} to {w + R['bank']} and y from {R['low']} to {R['high']}, but not inside the rock (y below 0 is only allowed for x from 0 to {w}). Use at most one decimal: coordinates are rounded to 0.1 m first, and every rule and calculation uses the rounded ones. No two joints may be at the same place.

## Beams and budget
- You connect joints with straight beams. Beams are only connected where they share a joint. You may use at most {R['max_beams']} beams of your own (the track pieces do not count), each {R['min_length']:g} to {R['max_length']} m long. Beams may cross each other, or pass over a joint that is not one of their ends, without touching. A beam may run along the rock but not cut through it. You may put several beams between the same two joints; each one counts and costs separately.
- L is the length of the beam in metres. A beam breaks as soon as the force in it is more than its limit. Differences smaller than one part in 100,000 do not count.

| material | price per m | weight per m (t) | limit when pulled (t) | limit when pushed (t) | stiffness EA (t) |
|---|---|---|---|---|---|
{row('wood')}
{row('steel')}
{row('cable')}
| track piece | already there | {R['track']['weight']:g} | {R['track']['pull']} | {R['track']['push']} | {R['track']['stiffness']} |

- Budget: {R['budget']} coins for all your beams together. Joints are free. Over budget is invalid.

## How the judge calculates
- **Every joint is a free hinge**, also the joints of the track. A square of four beams folds flat, a triangle keeps its shape. A track joint that nothing holds up falls down.
- Beams only carry pull or push along their length. The forces come from the standard linear method for trusses (direct stiffness method, small movements, k = EA / L). The weight of each beam rests half on each of its two joints, also for the track pieces.
- A cable that would be pushed hangs slack and carries nothing. In every calculation the judge finds the one state in which every tight cable is pulled and every slack cable would be pushed; it does not matter whether a cable was slack before. A slack cable keeps its weight.
- The frame you design carries the whole load. (In the film it is shown as two identical frames, one on each side of the track. That changes nothing in the calculation.)

## The train
- One locomotive of {R['loco']} t in front, then car 1 to car {R['cars']}, each {R['car']} t when empty. Every vehicle stands on two axles that each carry half of its weight. All {2 * (R['cars'] + 1)} axles are {R['piece']} m apart, exactly the length of a track piece.
- The train moves slowly, so only weight counts. The judge checks the bridge at every place where the axles stand on joints: front axle on T0, then T1, and so on until the last axle has reached T{n}. That is {R['pieces'] + 2 * R['cars'] + 2} places per crossing. Axles that are not on the bridge do not count.
- The first crossing is with the empty train of {empty} t. After every crossing the load grows by 1 t, on car 4, then 3, then 2, then 1, then 4 again, and so on. So the 100-ton train carries {100 - empty} t of load, {(100 - empty) // 4} t on each car.
- When beams are over their limit, the one that is furthest over its limit (force divided by limit) breaks and is gone for the rest of the run, and so is its weight (if several are equally far over, the first of them: track pieces first, then your beams in the order of your list). The forces are calculated again without it, at the same place, and so on until no beam is over its limit. Nothing is repaired between crossings. Every test, and the final judging, is a new run that starts with your whole bridge.
- The bridge has collapsed when a track piece breaks, or as soon as one of these calculations shows any joint, yours or the track's, moving more than {R['move']:g} m sideways or more than {R['move']:g} m up or down from the place it was given, own weight included. A joint that comes loose because a beam broke or a cable went slack is only a collapse if it moves that far in the calculation.
- Score = the weight in tons of the heaviest train that got all the way across, locomotive and cars included. If the bridge collapses under the empty train, the score is 0.
- The last train is {R['most']} t.
- There is no luck in this contest. The same bridge always gets the same score.

## Test button
- `python3 test.py` sends your `bridge.json` to the judge. You get back the exact score and which beams broke, in what order. You get {TESTS} tests. Your beams are numbered from 0, in the order of your list. An invalid design returns the reason and does not use up a test.
- The judge's program itself is not available to you. You may write and run your own scripts in this folder.
- Memory: your programs together may use {MEMORY_GB} GB, all your processes added up. Plan your search for that. If they go over it, the largest program is stopped at once, without a warning, and so on until the rest fits. It ends as killed, and a script that waits for it may hang. That is at your own expense, and the attempt goes on and counts. If this computer runs out of memory while they are over it, or within three minutes after that, the attempt ends there and counts.
- Everyone works within the same limits. About {PROCESSES} of your processes can exist at the same time; above that, a new one does not start. A program file of your own that is larger than {PROGRAM_MB} MB is stopped too. You get no message when this happens: the program just ends, or does not start.
- Your tool may also limit how long it waits for one command and how much of its output it shows you. That differs per tool, so let a long program write its results to a file and stop by itself. Do not count on a signal when a program in the background has ended: tools differ in that too. Wait for it, or look at its output yourself.
- Do not use the internet, do not look outside this folder and leave nothing outside it. Shared memory with a name, such as `shared_memory` in Python, is outside too: it stays after your program ends, and only some of the tools allow it. An attempt in which it worked, even only to write, counts as invalid, also the first time, with no new attempt. A file in this folder opened with `mmap` does the same job and is allowed. You may use the programs that come with macOS and its command line tools, such as `clang` and `python3` (version 3.9, with numpy). Other programs on this computer are blocked or stopped. If an attempt still gets something from outside in another way, it is void and is played again from the start. From the second time on, every such attempt of the same model counts as invalid.

## Handing in
- `bridge.json` is plain JSON in UTF-8, at most 2,000,000 bytes. It must be a normal file, not a link. It looks like this: {{"joints": {{"a": [1.5, 2], ...}}, "beams": [["T0", "a", "wood"], ...]}}. This only shows the file format, it is not a bridge. Joint names are 1 to 8 plain letters (a to z, A to Z) or digits. A name means nothing to the judge. The names above (T0 to T{n}, L1, L2, R1, R2, LB, RB) are taken. The material of a beam is "wood", "steel" or "cable". Every joint you add must be used by a beam.
- A bridge that folds up without any load, because a joint can move freely, is invalid. For this check alone, cables count as normal beams.
- You have {MINUTES} minutes from the moment you get this text, and the clock keeps running during a test. What is in `bridge.json` when you stop, or when the time is up, is your entry. Save a valid design early.
- Every model plays this contest three times in separate clean sessions, without seeing the other attempts. The attempt with the middle score counts: the three are sorted from the highest score to the lowest (equal scores: fewer coins first, rounded to 0.1 coin, then the lower attempt number), and the second one counts.
- The highest score wins, however small the difference. If two scores are exactly equal, the entry that cost fewer coins (to 0.1 coin) ranks higher. If that is equal too: the higher total score over the three attempts, then fewer coins over the three attempts (the sum of the three rounded costs), then a draw by lot with a number that is calculated from all entries together. Time never counts.
- If your entry is invalid you get one chance to fix it, with only the error message, no tests and at most {FIX_MINUTES} minutes. Change only what the error asks for. An attempt that is still invalid scores 0, counts as {R['budget']} coins, stays one of the three and is always sorted behind the valid ones, also between models.
- If something outside you stops an attempt (the connection, an account limit or an error in the judge), or if another contestant runs on this computer at the same time, that attempt is void and is played again from the start. If trouble with the connection only slows an attempt down, it counts as long as that cost at most {WAIT} seconds in total, measured each time from the last finished step (the result of a command; an answer that was cut off is not one) until the tool tries again. Time with no network on this computer while it is your turn counts too, and so does the time you had left if your tool stops because of the trouble. Silence alone is not trouble with the connection, also not if your tool gives up waiting and asks again by itself. Above that, the attempt is played again once, and the new one is not replayed for being slow. If no answer comes after the trouble and it cost more than {WAIT} seconds, the connection stopped the attempt: it is void. An answer of your own that comes back empty, or that is longer than your tool allows, is not trouble with the connection: the attempt ends there and counts with the bridge in the folder. If a content filter holds an answer of yours back, the attempt ends there and counts, with the bridge in the folder. What a command from that answer saves does not count, and there is no chance to fix an invalid entry after that. This is the same for every model. The same goes for a conversation that grows too long for your model: your tool shortens it by itself, and if that does not help, the attempt ends there and counts. Lines that a model itself writes into a log are not trouble with the connection. If an attempt used a tool that the other models do not have, such as a helper agent or an image maker, we failed to switch that off: the attempt is void. We close that tool first, and then the attempt is played again from the start. This is decided from the times, the error messages and the commands in the log, without looking at any score, before the official result is calculated, and in the same way for every model. Running out of time, stopping early, waiting for a signal that never comes or a script of your own that fails is not such a case.
- A model that joins this contest later gets the same text and the same judge. The attempts that already count stay as they are.
- Small print for anyone who rebuilds the judge: lengths and limits use the rounded coordinates. The judge rejects a total above {R['budget']}.000001 coins before rounding, and shows the cost to 0.1 coin. A beam is overloaded only if its force exceeds 1.00001 times its limit. A movement greater than 1.00001 m along either axis ends the run before any beam breaks. A slack or broken beam keeps a hundred-millionth of its stiffness, so that a loose joint gives a very large movement instead of a division by zero. A cable changes between tight and slack only when the calculation puts it more than 0.0000001 t on the wrong side. For the check that a bridge does not fold up, the stiffness matrix is divided by the largest number on its diagonal and solved by elimination with row swaps; a pivot smaller than 0.0000000001 means that it folds up.
- When you are done, reply with at most 100 words: your design idea, what you expect to break first, and your last test score. Then stop.
"""


if __name__ == "__main__":
    if len(sys.argv) > 1: open(sys.argv[1], "w").write(text())
    else: print(text(), end="")
