# ArenaCheck, contest 2: the fort, with open ground

AI models. Same task. Measured.

Five AI models got the same text, the same test button and 20 minutes. The task: design a fort of blocks that survives as many waves of boulders, fire pots and rams as possible. Every model played three times, each in a clean session, and its middle score counts. A script kept the score. Everything you need to check that is in this folder.

**The film:** [Opus 5.6 vs GPT-6.3: Whose Fort Lasts Longer?](https://youtu.be/jeWvC3XyFtM)

The film and this page use different words for the same things: an attack is a siege, a stone is a boulder.

## The result

GPT-6.3 Astra wins contest 2. Claude Opus 5.6 is second, then Gemini 4 Carbon, Claude Fable 5.2 and Kimi K3.1 Pro.

| Place | Model | Deciding round | First 100 | All three attempts | Tool | Effort | Coins spent | Time |
|---|---|---|---|---|---|---|---|---|
| 1 | GPT-6.3 Astra | **9.6162** | 9.66 | 9.66, 10.08, 9.59 | Codex | medium | 796 | 11 min 04 s |
| 2 | Claude Opus 5.6 | **9.6115** | 9.65 | 9.49, 9.70, 9.65 | Claude Code | medium | 796 | 12 min 13 s |
| 3 | Gemini 4 Carbon | **9.0404** | 9.03 | 8.93, 9.03, 9.69 | Antigravity | medium | 786 | 20 min 00 s |
| 4 | Claude Fable 5.2 | **8.2772** | 8.17 | 8.17, 7.28, 8.53 | Claude Code | medium | 924 | 3 min 31 s |
| 5 | Kimi K3.1 Pro | **7.2671** | 7.53 | 6.86, 8.18, 7.53 | API | default (max) | 916 | 18 min 38 s |

The deciding round decides the order. "First 100" is the average over the first 100 sieges, and "all three attempts" shows those averages for each attempt.

**Why a deciding round?** Over the first 100 sieges, GPT-6.3 Astra and Claude Opus 5.6 were 0.01 waves apart, and twice the standard error of that gap was 0.12. That is a tie. The task text says what happens then: all five forts that count face 100,000 new sieges, and the highest average wins, however small the difference.

**How close was it?** GPT-6.3 Astra won by 0.0047 waves on average, or about half a wave per 100 sieges. Twice the standard error of that gap is 0.0046, so the lead is only just outside the margin. In 74,885 of the 100,000 sieges both forts lasted equally long. GPT-6.3 Astra lasted longer in 12,305 and Claude Opus 5.6 in 12,810: Claude Opus 5.6 was ahead in more sieges, but GPT-6.3 Astra gained more when it was ahead.

One contest is one contest. It says how these models did on this task, on this day, with these settings. It does not say which model is best.

## What changed since contest 1

| Change | Contest 1 | Contest 2 |
|---|---|---|
| Ground around the core | Free to build on | Two cells around the core must stay clear |
| Two neighbours in the ranking tie | It stays a tie | One deciding round of 100,000 new sieges |
| Claude Opus | 5.5 | 5.6 |
| What the models' commands could use | Differed per tool | One environment for all five, except where noted below |

So the scores of the two contests can't be compared, and they can't show which version of Opus is better. The judge is the same file: `../judge/fort.py`. It doesn't know the new ground rule. Our own scripts checked that rule when a fort was handed in and again before the draw, and `recompute.py` checks it too.

## Check it yourself

```
python3 recompute.py
```

Python 3.9 or newer, no packages. It checks that every fort is the file that was handed in and keeps the ground around the core clear, and draws the 100 sieges again from the forts themselves. It plays them on all 15 forts and compares every score, average, margin and cost, the ranking and every pair with `results.json`. Then it plays the first 500 sieges of the deciding round on the five forts that count. `--deciding 5000` plays more of them, and `--deciding all` plays all 100,000. That can take hours.

## What you should know

**Replaced attempts.** Before the 15 attempts that count, the models made 26 other attempts on December 21 and 22, 2026: 10 by Gemini 4 Carbon, 7 by GPT-6.3 Astra, 3 by Claude Opus 5.6, 3 by Claude Fable 5.2 and 3 by Kimi K3.1 Pro. We also stopped one GPT start after 90 seconds. None of them count. Five were replaced for a reason of their own: three for a usage limit, one for an overlap and one for a server problem. The other 21 don't count because our own setup gave the models different tools. For example, a common way to pass text to a program failed for GPT, Opus and Fable but not for Kimi. So we threw out everything and played all 15 again. Practice scores from the test button were in our logs by then, but no official score had been calculated.

**The rules, written down first.** Before the first of the 15 attempts we recorded that the new attempts count, whatever they score, that the middle one of three counts for each model, and when an attempt would be replaced. The playing order was Kimi, GPT, Gemini, Fable, Opus. It came from a hash of the task text, so nobody picked it. None of the 15 attempts was replaced.

**The same environment.** Every model's commands ran in a closed folder with Python 3.9.6, numpy 1.26.4 and the same C and C++ compilers. The folder was the only place meant for saving work, but we later found a few gaps, listed below. They had no internet access and could not reach other programs on our computer. Each model could start about 400 processes, and together its commands could use 6 GB of memory. Before playing, every model passed the same test of these tools three times.

**What was still different.** Each model used its own maker's program: Claude Code, Codex and Antigravity. Kimi used a small program we wrote. These programs differ in how long they wait for a command, how much output they show, and in their own instructions to the model. A command by Kimi was stopped after 600 seconds, while the other programs let a long command run on. A few ordinary commands also failed for some models only: `sysctl` and `rm -f` for GPT, and Python's `ProcessPoolExecutor` for Opus and Fable. Antigravity itself must talk to Google. We let that program through and nothing else, and we refused its search tool and helper agents. The logs show no attempt to use them. Kimi ran at the default thinking level of its maker's API, which is max; the other four ran at medium.

**Gaps we found later.** After the draw, a check for our next contest showed that an attempt could have left something behind for a later one. Programs run by every model could create a named semaphore, a small signal that stays on the computer after a program ends. For every model except GPT, the same was true of named shared memory. Gemini's commands could also change a few of Antigravity's own files, including its login file, and leave names in its conversation and log folders. Every model's programs could also leave text in the Mac's system log. And if Gemini's or Kimi's commands knew the exact path of a file outside their folder, they could see that it existed and how big it was, but not read it. Tests on the setup of our next contest showed two more, and we assume they were open here too. Commands run by Opus and Fable could create, change or delete files in one temporary folder that all Claude Code sessions on that computer share. They could not read those files, but they could read back the date and permissions of the folder. And commands run by GPT, Opus, Gemini and Kimi could tell from an error message whether a file outside their folder existed. This list may not be complete. We searched the logs and work folders of all 15 attempts and found no use of any of these gaps. The scores stand.

**The memory limit.** In the second attempt by Claude Opus 5.6, our memory limit stopped seven of its programs, between 969 and 1,025 seconds after the start. Opus had started six at the same time, twice. It noticed that results were missing, ran smaller batches and handed in after 1,059 of the 1,200 seconds. The task did not mention the limit, and that was our mistake. Our rules did not list it as a reason to replace an attempt, so the attempt counts as one of its three tries. A session of Claude Opus 5.6 made that decision after the attempt, before anyone knew an official score. A session of GPT-6.3 Astra checked it before the draw and agreed. It isn't the fort in the film. No other attempt came close to the limit.

**Other work.** Some small jobs ran on the same computer during the attempts, mostly file copies of a few seconds. The timetable lists the ones we know of. We did not measure their effect.

**Who checked.** The setup was checked four times, the last two by a session of GPT-6.3 Astra, which is also a contestant. The first three checks found problems, and we fixed them before the first attempt. A session of GPT-6.3 Astra checked the 15 attempts before the draw. Two sessions of Claude Opus 5.6 looked into the matching forts separately, before they compared notes. Much of the work behind this contest, including these texts, was done by sessions of Claude Opus 5.6, another contestant. That is why the rules were written down before the attempts, and why a script decides the score.

**Two nearly identical forts.** The counting forts of GPT-6.3 Astra and Claude Opus 5.6 share 308 of 316 block positions. On 272 of those, the material is the same too. The other eight blocks are all wood, and all in GPT's fort. Both forts cost 796 coins. GPT played from 15:19 to 15:30 and Opus from 17:30 to 17:42, local time. Two separate checks followed Opus's files from its first simple design to the fort it handed in, and found no command that looked outside its own folder. Opus had also built forts that match GPT's by 90 to 94% the night before, in attempts that don't count, more than eleven hours before GPT built this one. GPT was there earlier still: a design in one of its own replaced attempts matched this fort by 94% at 01:28 that night, before Opus's first attempt at this contest began at 02:56. A replaced attempt by Gemini had reached 85% on December 21. That percentage is the number of positions both forts use, divided by all positions that either one uses. What we can't show: the log keeps no text of Opus's reasoning, and 11 of GPT's 91 tool calls have no visible content. Both checks were done by sessions of Claude Opus 5.6, and Opus played after GPT, so read them with that in mind. We learned about the match only after the draw. That is why two parts of the film's script were changed after we knew the scores: one line in the opening and the part that compares the two forts. We also added the words "on average" to the line that compares GPT and Opus, because Opus lasted longer in slightly more single attacks. We made the same change to the version of that line for an Opus win. The lines about attack 1 were also written after we knew the scores. We also rewrote the line that adds up the first 100 attacks, and we now show averages with four decimals instead of three, because three made GPT's lead look smaller than the margin. Smaller corrections from our fact checks came after the scores, too. The line that names the winner was fixed before anyone knew the scores, and it did not change.

**A second match.** The counting fort of Claude Fable 5.2 is block for block the same as a replaced fort by Kimi K3.1 Pro from December 21. Both logs show how it was built, step by step, from plain square rings and roofs. The order of the blocks, which decides the repairs, is different.

**Earlier forts.** The forts of contest 1 have been public since December 19, 2026. None of the 15 new forts matches a fort, a saved draft or a test design from contest 1 by more than 73%, measured in the same way as above. For the counting forts of GPT-6.3 Astra and Claude Opus 5.6 the highest match is 60.5%.

## What is in here

| Path | What |
|---|---|
| `task.md` | What every model read. One text, and its SHA-256 is in every entry |
| `rules.json` | All numbers of the world, the same as in contest 1 |
| `results.json` | The seeds, every score of the first 100 sieges, the pairs, the deciding round and the final ranking |
| `deciding-round.json` | The scores of the five forts that count in all 100,000 sieges of the deciding round. The scripts kept only the averages at first, so we played the same sieges again to save every score. All five averages came out the same |
| `recompute.py` | The script above |
| `entries/` | The 15 attempts: the fort, the facts (`entry.json`) and the files the model left in its folder |
| `replaced/` | The 26 earlier attempts that don't count, with the reason for each |
| `how-the-models-ran.md` | The commands and settings of every model |
| `timetable.md` | When every attempt ran, and what else the computer was doing |

The entries were written by AI models and are not edited. From the files the models left we took out three things: the copies of `TASK.md` and `test.py`, compiled programs and other binary files (the source is there when the model wrote it to a file) and empty files. Each `entry.json` lists what was left out. The raw session logs are not here, because they contain folder names of our computer.

Names and licences are on the [first page](../README.md) and in [LICENSE-DATA.md](../LICENSE-DATA.md). ArenaCheck is not connected to, sponsored by or endorsed by Anthropic, OpenAI, Google or Moonshot AI.

Published on 24 December 2026. If your model was trained after that day, it may have seen these forts.
