# ArenaCheck: the train bridge

AI models. Same task. Measured.

Five AI models got the same text, the same test button and 20 minutes. The task: design a railway bridge for at most 800 coins. A train crosses it again and again, one ton heavier every time, until the bridge collapses. The heaviest train that got all the way across is the score. Every model has three scores, each from a new, clean session, and the middle one counts. A script kept the score.

**The film:** https://youtu.be/HMJfn078n7o

## The result

|  | Model | Tool | Effort | Tons | Coins | All three attempts |
|---|---|---|---|---|---|---|
| 1 | Claude Opus 5.6 | Claude Code | medium | **692** | 797.1 | 692, 692, 696 |
| 2 | GPT-6.3 Astra | Codex | medium | **645** | 798 | 640, 668, 645 |
| 3 | Gemini 4 Carbon | Antigravity | medium | **492** | 797.1 | 420, 513, 492 |
| 4 | Claude Fable 5.2 | Claude Code | medium | **296** | 796.6 | 481, 296, 200 |
| 5 | Kimi K3.1 Pro | API | high | **61** | 697.9 | 61, 0, 225 |

What every attempt used, of at most ten test runs and 20:00 minutes:

| Model | Attempt 1 | Attempt 2 | Attempt 3 |
|---|---|---|---|
| Claude Opus 5.6 | 692 tons, 5 test runs, 17:50 | 692 tons, 6 test runs, 12:02 | 696 tons, 4 test runs, 17:14 |
| GPT-6.3 Astra | 640 tons, 7 test runs, 19:03 | 668 tons, 10 test runs, 19:47 | 645 tons, 10 test runs, 19:56 |
| Gemini 4 Carbon | 420 tons, 1 test run, 20:00 | 513 tons, 2 test runs, 20:00 | 492 tons, 2 test runs, 19:52 |
| Claude Fable 5.2 | 481 tons, 4 test runs, 10:51 | 296 tons, 2 test runs, 3:02 | 200 tons, 1 test run, 4:30 |
| Kimi K3.1 Pro | 61 tons, 1 test run, 20:00 | 0 tons, 5 test runs, 20:00 | 225 tons, 10 test runs, 6:15 |

There is no luck in this contest: the same bridge always gets the same score. If two scores are exactly equal, the bridge that cost fewer coins ranks higher.

Every attempt counted; none was played again.

One contest is one contest. It says how these models did on this task, on these days, with these settings. It does not say which model is best.

## Check it yourself

```
python3 recompute.py
```

Python 3.9 or newer, no packages. It checks every bridge against the SHA-256 in its `entry.json`, drives the train over all fifteen again, and compares every score and the ranking with `results.json`. Then it repeats every test the models did during their attempts, with the score, the coins and what broke. Times, notes and decisions can't be checked from outside, because only we have the logs.

## Beat them

```
python3 join.py start my-bridge
python3 join.py score my-bridge/bridge.json
```

`start` makes a folder with exactly what the models got and runs the judge for 20 minutes. `score` shows how heavy a train your bridge carries, what broke first, and where you would have ended.

## Our search program

We wrote a search program and gave it twenty minutes too. It starts from four simple bridges that we drew, makes a random change each time, and keeps it if it helps. Early on it sometimes keeps a change that makes things worse, so it doesn't get stuck. The four searches ran at the same time, on another computer than the one of the models. The program was written with Claude. It calculated 6,748,784 bridges and got to **513 tons** for 795 coins. We chose the program and its settings before we knew the result, and ran it after the rules were locked.

We also gave this program much more time: three hours for each of six searches, with the same budget. Its best bridge carries 632 tons for 799.9 coins: `search/best-longer-run.json`. It had more time than the models, so we don't compare it with them.

It is not a contestant. It had the same coins and the same twenty minutes as the models, but it only calculates. It ended 179 tons below the winner. The best single attempt of a model was 696 tons. The program, `search/search.c`, is also a second judge, written apart from `judge/bridge.py`; both give the same score for every bridge that was handed in.

```
cc -O3 -march=native -o search/search search/search.c -lm
cd search && bash run.sh my-run
```

## How it was kept fair

One thing you should know: this arena, the judge and this page were built with Claude, and two of the five players are Claude models. The model that did most of that building, Claude Opus 5.6, also won. So we looked for anything of ours that could have helped it. Every attempt ran in a new empty folder, closed off from our own files, and in the logs we found no command that reached them. We also went through the bridges in our own files for this contest: almost 600 different ones, and 277 of them are valid with at most 800 coins. None of those 277 carries more than 632 tons. That one came from a three-hour search before the contest. It started from an arch, but it ended with cables from one side to the other under the track, the same basic idea as the bridges of Opus and Gemini that count. All three bridges by Opus carry more, and so do all three by GPT. That is why the judge is a script and not an AI, and why the task, the judge and the ranking were locked before the first attempt that counts. GPT-6.3 Astra read the task and all of that code before we locked it, to look for anything that helps one model. Kimi K3.1 Pro read the task, to see if anything in it was unclear.

| Rule | How |
|---|---|
| Same task for everyone | One text, `task.md`. Its SHA-256 is in every entry |
| Same tools for everyone | The same `python3` with numpy and the same C compiler, tested with real programs inside every sandbox |
| Same limits for everyone | The programs of a model could use 2 GB of memory together, at most about 400 could run at once, and a program file of its own above 50 MB was stopped. The task said so. If we stopped one, it is in `entry.json` under `programs_we_stopped` |
| Nobody could see the judge | It ran outside the folder of the model. The model only had `test.py`: 10 tests, the score and what broke |
| Nobody could see another entry | Every attempt ran in a new empty folder. The sandbox closed off the folders of the other attempts and our own files |
| No choosing afterwards | All attempts are here. Whether an attempt counts was decided from times, messages and commands, before anyone saw a score, by two referees: GPT-6.3 Astra and a fresh session of Claude Opus 5.6. Both of those models also play. So when a referee's own family plays, the vote of the other one counts. In the list of commands that they read, every number of two or more digits is covered, because a model can type its own score. If a referee sees one anyway, a fresh session of the same model votes instead, and if that one sees it too, the owner of the channel decides. If the two disagree about Gemini or Kimi, the owner of the channel decides, also before any score. Before the count, and again before this folder was made, a script compared every decision with the log, the votes and the rules |
| Same trouble, same consequence | The four tools react differently when something goes wrong. What counts is what happened to the model, not how its tool reports it. Before the first attempt we played 63 situations to each tool, from an empty answer to a model that thinks for minutes, with a fake service on our own computer and no model, and our code had to give the consequence that the rules set. In 59 of them all four ended the same way. The others are in the table below, see "A conversation that gets very long" and "One short error from the service". With Claude Code we also played seven more, to try four kinds of content filter with both Opus and Fable. In five more, trouble or a content filter came first and then another model answered. We played those with every tool except Codex, which always names a filter when the model changes. And we played one with Codex only, in which its service says that the model is at capacity. If a model gives an empty answer, or one that is longer than its tool allows, the attempt ends there and the bridge in the folder counts; `entry.json` then says so under `ended_by_own_answer`. If a content filter holds an answer back, the attempt ends there too and counts, with the bridge in the folder; what a command from that answer saved does not count, and there is no chance to fix an invalid bridge after that, see "After a content filter". Trouble with the connection needs proof from outside: an error from the service, a connection that the other side refused or broke, or no network on our computer, which we checked every 15 seconds. Up to 120 seconds of it counts. Above that, the attempt is played again once if the model came back, and it is void if it did not. If a tool stopped with an error that nobody knows, the attempt counted when at most two minutes were left; with more time left, the two referees decided from the log. The same rule held for anything else that our checks did not know: nothing counted or was void by itself. The referees read only the log, before anyone looked at the bridge. If it named trouble with the service or the connection, the attempt was void. If it did not, it counted. After two void attempts in a row of the same model, the contest waited until we had checked the connection |
| Enough credit for a whole attempt | We play through our own accounts, and those have limits. Before every attempt we read how much was left, after the attempt before it had ended, and it only started with a fixed amount left: 5% of the week for Opus, Fable and GPT, 10% for Gemini and 1 dollar for Kimi. For Kimi, 60 cents also had to be left of the small budget that the owner had set aside for this film. For GPT, Gemini and Kimi that was more than the most expensive attempt we had measured. For Opus and Fable we had only measured the cost in dollars, not the share of a week. If an account also has a window of five hours, 45% of that had to be left; with ours, that was only so for Gemini when we locked the rules. With too little left, a model played that attempt later. The order does not change what a model gets: every attempt starts in a new empty folder with the same frozen task, programs and version. All scores stayed closed until the last attempt was in. If the service itself said during an attempt that our limit was reached or our balance was used up, that attempt was void, for every model: it is our account, not the model. An error because the service was too busy is not that. It is ordinary trouble with the connection, with the same 120 seconds |
| Memory of the computer | An attempt only started when the computer was calm, with at least 3 GB of memory that could be freed at once. During every attempt we measured its memory every fifteen seconds, for all five models. A model's own programs could use 2 GB; the task says so. If the computer ran short, up to 120 seconds of it counted. Above that our code decided, from the measurements and before anyone saw a score: the attempt was void if the model's programs had stayed within their 2 GB, and it counted if they had gone over it. If almost nothing was left, our script stopped the attempt, with the same rule: void within the 2 GB, and over it the attempt ended there and counted with the bridge in the folder. The task tells the models what happens if they go over it. It does not tell them that a shortage within it could lead to a new attempt, so that no model could aim for that. `entry.json` has the numbers under `computer_short_of_memory`. For every attempt that ran to its end, `computer_memory` shows the tightest moment we measured, so you can compare how busy the computer was for each model |
| A draw by lot that nobody can steer | Its number is calculated from all fifteen bridges together |

Claude Code, Codex and our Kimi tool had no internet. Antigravity (Gemini) needs a connection to Google to work, so we could not close it completely. We searched every log for commands that reach outside, and read every command that Gemini gave, as far as the log of its tool shows it. Found: none. A command counts here as soon as it holds a word such as `curl`, `socket`, `syscall` or `retrying in`, also when it stays inside the folder. The log of Antigravity does not show everything. It has 98 steps of Gemini. In 44 of them Gemini ran a command, and 12 of those are cut off after 512 characters. In 39 steps it wrote or changed a file, and there the log gives only the name of the file. The last version of each of those files is in `entries/`, but six of them had earlier versions that we did not see. So we also searched every text file that the models left in their folders for programs that reach outside. We found none there either.

If `wrote_in_log` is in an `entry.json`, the model itself wrote lines into the log of its tool that look like trouble with the connection. Such lines do not give a new attempt. Both referees and the owner of the channel all voted that it counts, and the command is there to read. If `command` is in an entry that counts, without `wrote_in_log` and without `invalid`, the referees pointed at that command, and the owner of the channel decided that it used nothing from outside. With `invalid`, that command is the reason. `shared_memory` says whether shared memory with a name worked in that attempt: something was written to it or read from it. Only Claude Code allows it, so for Opus and Fable every decision other than "it counts" has to answer that question, also when our search saw nothing. The only exception is an attempt that our own script cut short: there is nothing to count, so it is always played again. If it worked, the attempt is invalid right away. Did the referees point at a command that names it? Then the normal vote was enough to say that it worked. In all other cases all three had to agree that it worked. All three also had to agree that it did not work, if any command names it or uses a low-level way in, such as the number of a system call, or if our search saw nothing from outside in the command they pointed at. If they did not agree, the contest waited until the owner of the channel had read the log and both arguments and decided. The reason then says so, and the votes are in `referee-notes.json`.

How many attempts a content filter of the maker ended, of the three that count for each model. We decided before the first attempt to publish these numbers, also if they are all zero. For Gemini we read it from the conversation file that Antigravity keeps.

The last column counts the attempts in which the bridge had changed after a command from the held-back answer, or a later one, had started. Our script then put it back to how it was just before. If there was no bridge yet, it removed the new one. An attempt in which a filter ended only the repair round counts here too.

| Model | Attempts that a filter ended | Of those, we undid a later change to the bridge |
|---|---|---|
| Claude Opus 5.6 | 0 | 0 |
| GPT-6.3 Astra | 0 | 0 |
| Gemini 4 Carbon | 0 | 0 |
| Claude Fable 5.2 | 0 | 0 |
| Kimi K3.1 Pro | 0 | 0 |

No attempt of the winner, Claude Opus 5.6, was ended by a filter.

Before the contest, GPT-6.3 Astra played one trial attempt, so we could see that everything works. We chose GPT before we knew anything, because this contest was built with Claude and we did not want to tune it to a Claude model. It did not count. The budget was 1,000 coins then, and the trial showed that this was too much: the bridge carried 889 tons, more than the strongest bridge we knew. That one came from our own search program, with 1,000 coins and three hours: 752 tons. The limit was 90% of that. We had written down the limit before the trial, and also what would happen above it: the budget would go down to 800 coins. So it did, and we ran the tests of the judge, the ranking and the rules again. The trial is in `trial/`: the bridge, its score, what the judge said, and the rule as we had written it down. The Dutch file has only the two rows of the table. That we would run the tests again, and that nothing changes in between, stood right below it in the plan. It is not part of the result, and you can't compare its score with the others: with 1,000 coins it is another task than with 800. Before the first attempt of the contest we fixed those files. The sha256 of their list, `trial/SHA256SUMS`, is `55841fb75ce69ad23774621bc481bd78a3adb18c3fbb4e4233ad70acbbaa1287`. There was no second trial, because then we would have been tuning the contest to one player. What this means for a fair contest is in the first row of the table below.

Before the contest we also tried 800 coins with our own search program. We had written down four limits first. It met three and missed one. Its best bridge after twenty minutes should carry at most 90% of the bridge from one search of three hours, which we had picked beforehand. It was 509 of 564 tons, which is 90.2%. So we have not shown that 800 coins is tight enough: the best bridges may end up close to the most that is possible, and then the scores say less about the difference between the models. We kept 800 coins, the same for all five. We did not move the limit. Five more searches of three hours were done by the next morning, a day before the contest started. The best of those carries 632 tons, the bridge we mention at the top of this part. We did not use them for this limit: it was about the one search we had picked, so it stays missed. One thing was not as we had written it down: the four searches of twenty minutes ran one after the other, not at the same time, so they could calculate more. We don't know if the limit would have been met otherwise. These are earlier runs than the one under "Our search program".

We locked the rules twice. The first time was on 23 December 2026, to play the next morning. Then another project of ours needed this computer during those hours, and with that work going on it would not have been equally quiet for all five. So we withdrew the first lock and locked everything again with another day. No attempt had been played. Only the playing day changed, and with it one start time: Fable was not allowed to start before 08:05 that Thursday, because our Claude credit began again at 08:00. We also wrote down that the day could only move again before the first attempt, and only for all five at once. The task, the judge, the ranking and our code did not change.

## What happened while they played

We wrote down these events before the count, except three: that Fable stopped early, and the last two points. After the count we added details, such as the numbers about macOS and the sentences about the winner and the referees.

**We repaired a script between two models, without asking the referees first.** That broke our own rule: any change during the contest needs the signature of both referees before the next attempt. On 25 December 2026 at 09:07, between the attempts of Kimi and Fable, our script that reads how much credit is left refused to start Fable. The builder, a session of Claude Opus 5.6 that was not playing, repaired it at 09:09. The limit stayed the same: the lowest of the two weekly meters counts. The task, the judge and the playing time did not change either, and no attempt was running. This is the old line and the new one:

```
old: if [[ $S == fable ]]; then [[ $t =~ 'Fable-week ([0-9]+)%' ]] && { fw=$(over $match[1]); (( fw < w )) && w=$fw } || { print "..."; exit 3 }; fi
new: if [[ $S == fable ]]; then if [[ $t =~ 'Fable-week ([0-9]+)%' ]]; then fw=$(over $match[1]); if (( fw < w )); then w=$fw; fi; else print "..."; exit 3; fi; fi
```

The old line also stopped when Fable had as much or more left on its own meter than on the general one. Both referees reviewed the repair only after all fifteen attempts. They called it a mistake in the procedure, found that it helped nobody, and accepted it. No attempt needed a decision of the referees: they checked all fifteen, and found no reason to void one or play one again.

**Codex did some work while Opus played.** We compared the begin and end times of all fifteen attempts with each other and with every other contest folder on this Mac: no other contestant played. But between 09:35 and 10:17, Codex used about 13 seconds of processor time. We suspect that it was an office program on this Mac, because of when it started and stopped. We did not look into its logs, because they are private. We see no way in which this could have helped Opus: work next to an attempt takes computing power away from the player, and in the logs no command of Opus went outside the folder of its attempt. Our fixed speed test, the same calculation before each group of attempts, on one core and on all ten at once, took:

| | GPT | Gemini | Kimi | Fable | Opus | After the last attempt |
|---|---|---|---|---|---|---|
| one core | 0.523 s | 0.525 s | 0.541 s | 0.532 s and 0.537 s | 0.525 s | 0.524 s |
| ten cores | 0.867 s | 0.898 s | 0.888 s | 0.888 s and 0.919 s | 0.874 s | 0.880 s |

**GPT answered three questions about our next contest while Gemini played its second attempt.** They were about the rules of that contest, not about bridges, and GPT ran on computers of its maker, not on this Mac.

**Fable stopped early.** In its second attempt, the one that counts, it handed in after 182 of the 1,200 seconds. Its last message starts with: "Time is nearly up, so I'm stopping here with the 296-ton design saved in `bridge.json`." It still had seventeen minutes. We don't know why it thought that. The task gives everyone 20 minutes, in the same words. Two attempts that don't count also ended within seven minutes: Fable's third after 270 seconds, and Kimi's third after 375.

**We stopped two programs of Fable.** In its third attempt, a program of the model used 2.2 GB of memory at second 132 and again at second 137. The task named the limit of 2 GB. It did not happen in any other attempt.

**Not everything on this Mac was the same in every group of attempts.** macOS did some work of its own, mostly indexing photos and files, and a few programs of the owner were open in one group and closed in another. No attempt was void because of that. Opus, the winner, had the quietest computer: about 0.3 of a core less other work than Gemini, which had the busiest. We can't say if that made a difference. The computer has ten cores. This is about how many of them were busy with something else than the player, on average over three attempts. We measured once a minute. We left out the programs that a player had compiled itself, and also every program called claude, codex, node, antigravity or python, because we can't tell from the name whose it was. Together, claude, codex, node and antigravity took less than 0.1 of a core in every group.

| | GPT | Gemini | Kimi | Fable | Opus |
|---|---|---|---|---|---|
| macOS, indexing | 1.06 | 1.17 | 1.04 | 1.03 | 0.89 |
| other programs | 0.09 | 0.12 | 0.12 | 0.08 | 0.09 |
| together | 1.15 | 1.29 | 1.16 | 1.11 | 0.98 |

We also listed the programs that used 100 MB of memory or more, before every attempt and a few times in between. Chrome, Claude and Node were on every list. The others came and went: parts of macOS (such as its indexing programs, the contacts service and a web page process), a network program, Python, Codex, which was missing from three of the five lists in Fable's group, Antigravity, which was on no list in the group of Opus, and two programs of the owner, which were only on lists in the groups of Gemini and Kimi. So the programs that were open were not the same for everyone.

Python worked hard during Kimi's first attempt and GPT's second one. We infer that those were programs of the players themselves, because in the 33 minutes between the attempts all Python on this Mac together used 5 seconds. We did not measure whose they were.

**Our own Claude sessions were open too.** Many sessions of our studio were open, almost all of them idle. The session that built this contest wrote short notes and messages, and it uses the same Claude account as Fable and Opus. The weekly meter of that account said 16% before each of their six attempts. That meter is coarse, so don't read it as a measurement.

**Nobody went silent for long.** While it was a model's turn, the longest time without a new line in the log was 293 seconds, in the third attempt of Gemini. So the 300 seconds from the table below never came into play. In Kimi's first attempt the log stood still for 596 seconds, until the time was up, because a program that Kimi had started was still running.

**We ran our search program for the film after the count.** Our plan said that we would do that before we knew any score. We did not, and that was our mistake. The program, its four starting bridges, its starting number and its twenty minutes were locked with the rest, so there was nothing left to choose, and we ran it once. It ran on another computer, with four searches at the same time and other work next to it. It tried 6,748,784 bridges, and its best one carries 513 tons.

## What is not equal

| Difference | Why it matters |
|---|---|
| GPT played this task once more than the others | That was the trial attempt, with a budget of 1,000 coins. In the contest GPT started from an empty session, like everyone else, and could not see its trial, so it could not learn from it. But we did set the budget after we had seen a bridge by GPT, and not one by any other model. We can't say if that helped or hurt GPT |
| Each model ran in its own tool | Claude Code, Codex, Antigravity, and for Kimi a small loop of our own. You see a model together with its tool |
| Every tool has instructions of its own maker | We left those as they are, and put our own line in the first message of every model |
| Claude Code and Antigravity keep a small hidden settings folder (`.claude`, `.agents`) next to `TASK.md` | It holds rules of our sandbox, nothing about the task |
| Each tool has its own limits for one command | How long the model waits for a command and how much of its output it sees differ per tool. A long command goes on in the background with all of them. The task tells every model to let long programs write to a file |
| The longest single answer differs | 128,000 tokens for Opus, Fable and GPT, 131,072 for Kimi, and 65,536 for Gemini, which is the lowest. We could not make them the same: Codex gives us no setting for it, and Gemini does not go higher |
| After a content filter, the attempt ends there, with every tool | Left alone, the tools do different things when a content filter holds an answer back. Claude Code asks at most once more, Codex not at all or five times more, and Antigravity four times more. An extra answer is an extra chance. So we made it the same for all five: the attempt ends at the first answer that a filter holds back, and it counts. Our script read the log four times a second and stopped Claude Code, Codex and Antigravity there. Our loop for Kimi stops by itself. A filter never gave a new attempt. If no command from that answer had started, the bridge in the folder counts, also if a program that the model had started earlier saved it during that answer. If a command from that answer, or a later one, had started, our script put back the version from just before it. After a filter there is no chance to fix an invalid bridge, for no model: a file from the held-back answer could otherwise still become the bridge. That matters because Claude Code and Codex run a command as soon as it is complete, also if the filter then holds back the answer it was in. Antigravity and our loop do not. Our script looked at `bridge.json` forty times a second and kept every version it saw. The later one is then in the folder as `bridge-after-filter.json`, and `entry.json` says so under `bridge_put_back`. There, `bridge_sha256: null` means that there was no bridge yet. If the bridge had not changed, there is no `bridge-after-filter.json`. We only put back `bridge.json`, not the other files of the model. Claude Code does not always write it down. If the service breaks off an answer with a filter error before the first word or in the middle of a thought, it just starts over. We tested this with a filter before the first word and in the middle of a thought, and our code recognizes both by the order of the lines in the log, at the moment Claude Code asks again. After a complete thought, Claude Code writes the filter down itself. The referees saw every answer that our code recognized as held back before anyone looked at a bridge, and `entry.json` lists them under `content_filter_moments`. If a company breaks the connection after a filter and does not say why, no tool can see that it was a filter. That is the same for all five models, and then it counts as trouble with the connection. The log of Antigravity only says that an answer failed, not why. The reason is in its conversation file, and our code read it there. With Gemini, a filter can also mean that the answer looked too much like existing text. Antigravity writes down the same code for that as for unsafe content, so we could not treat them differently. We saw it happen before the first attempt: Gemini had to write the numbers from 1 to 300 in words, and the service broke that off halfway, more than once. In twelve short tests with coordinates, lists of beams and code it never happened. GPT-6.3 Astra asked us to end every attempt at the first filter, and to make sure that a command from the held-back answer can't improve the bridge that counts, when it read the rules before the first attempt. One mistake of our own: until 23 December 2026, 15:35, our fake service asked Codex to use a tool that does not exist, so we thought that Codex does not run such a command. We found it before the first attempt, repaired the test and played every situation again |
| A filter can hand the work to another model | Claude Code would by itself let an older Claude model go on after a filter. We turned that off with a setting from its manual, so it stops. With GPT the service does it, and Codex has no setting for it: it writes "model rerouted" in its log, with the filter as the reason, and our script stops it there. The consequence is the same for every model: the attempt ends there and counts, with the bridge in the folder; what a command from that answer saved does not count. If the other model had already started a command, that does not count either: our script put back the bridge from before it. If a filter ended an attempt, in this way or because it held back an answer, `entry.json` says so under `ended_by_content_filter` |
| Silence is not trouble | A model that thinks for a long time and a connection that died look the same in a log: nothing happens. So silence never gave a new attempt, to any model, and the attempt counts with the bridge in the folder. Left alone, some of these tools give up on a silent service after three to five minutes and ask again. Asking again can help a model to get going, so we wanted this to be the same for all five. For four of them it is: the tools of Opus, Fable, GPT and Kimi wait longer than an attempt lasts. We could not do that for Gemini. Its tool, Antigravity, hangs up after 300 seconds of silence and asks again, and we found no setting for that in its manual. We measured this over the real connection before the first attempt: in 21 minutes of silence it asked again three or four times, and the other tools did not. We had decided before that test what to do then: the rule stays the same, and we tell you. So after five silent minutes Gemini can get going again and the others can't. It does not get those minutes back. We could have set the other four back to about five minutes. We did not: we had decided before the test to change nothing for them. With our fake service Antigravity kept waiting for 20 minutes, so we only saw this over the real connection. GPT-6.3 Astra read this rule before the first attempt and called it "a real competitive advantage". It still advised us to keep the rule, for three reasons: we had fixed it before the test, we say it openly, and it gives no extra time and no new attempt |
| GPT uses a connection setting of ours | Codex does not let you change how long its own connection waits. So we gave it an entry of our own for the same service, with settings from its manual: more patience with silence and with errors, and a plain connection instead of a WebSocket. It calls the same address with the same login. We caught the first question it sends over a plain connection, with and without our entry, and it was the same, apart from numbers and times |
| One short error from the service | If a service keeps failing with a server error, such as 503, every tool keeps asking for about two to three minutes. If it refuses our login, every tool stops within seconds. The playing time that a tool leaves unused counts as lost time too, so the consequence is the same: void, unless at most 120 seconds were lost. Two differences remain, and there is no setting for them. If the service starts an answer and then reports an error inside it, before any thought or word, Antigravity stops at once and the other three ask again. And Codex: after a plain "too many requests" (error 429) it stops at once. It also stops at once if the service says inside an answer that the model is at capacity. If that error ends soon, the other three go on, with that time lost, and their attempt counts. The attempt of the model whose tool stopped is then void and played again, unless its time was almost up. This does not depend on how good the bridge was, and it was decided before anyone saw a score. Every void attempt is in this folder with its reason |
| Which model answers | Claude Code and our loop for Kimi write down which model gave each answer. If a maker put in another one and the log showed no content filter, the attempt ended there too: our script stopped it. The referees then decided from the log alone, before anyone looked at the bridge. If the log named trouble with the service or the connection between the last answer of the player and the switch, the attempt was void. If it did not, it counted with the bridge in the folder. If the other model had already started a command, it was void in any case. If a content filter had held back an answer before the switch, the attempt had already ended there: then it counted, also with trouble before or after that filter. Antigravity writes trouble in a log of its own, and our code read that as well. Our code did not accept a decision against these rules. There was one exception: Gemini can write in the log of Antigravity itself, so if both referees and the owner of the channel agreed that it had done that, the attempt counted. `entry.json` says so under `ended_by_another_model`. For GPT we only see a switch if Codex reports it, and the version we used always names a content filter as the reason. For Gemini the name is in the conversation file of Antigravity, as soon as an answer is complete. We locked the version of every tool and checked the program file itself before every attempt, so all attempts with the same tool ran on the same program. What a maker changes in its own service between two attempts, we cannot see for any model |
| A conversation that gets very long | Every tool makes it shorter in its own way, before everything the model can read is full. In our loop, Kimi writes a summary itself at 80%, and goes on with the task and that summary. If the service still says that it is too long, Claude Code and our loop make it shorter and go on, and Codex and Antigravity stop. With every tool the attempt then counts. We could not make this the same: Claude Code does not write down why it makes a conversation shorter, so our script cannot stop it there. We can see how long the conversations were for four models. Gemini had the longest one of those four, about 138,000 tokens. Opus, Fable and Kimi stayed below 60,000, and about a million fit. Codex does not write down how long each question was |
| A tool that the other models do not have | We switched off what only one tool offers, such as a helper agent or an image maker. If a model still used one, that was our mistake: the attempt was void, every time, also if something from outside came in. The one exception is an attempt in which shared memory with a name worked too: that one is invalid. Then the whole contest stood still until both referees had signed that the tool was closed and that we had proved it. If that happened, it is in `tools-closed.json` |
| Effort settings have the same name, not the same meaning | Opus, Fable, GPT and Gemini played on medium. Kimi has no medium: it knows low, high and max. It played on high, the middle one of the three. We checked the setting in the first question that each tool sends. See `how-the-models-ran.md` |
| Python does not work the same in every sandbox | In Claude Code `ProcessPoolExecutor` stops with an error and `multiprocessing.Pool` works. Shared memory with a name works only in Claude Code, so the task forbids it for everyone. A Claude attempt that uses it anyway, even only to write, counts as invalid at once, with no new attempt |
| A few things could outlive an attempt | Models may not leave anything behind for a later attempt; the task says so. We closed the places we found that could hold a message, except four that we could not close without breaking normal work: a named semaphore (all five), named shared memory (Claude Code), a number in the notification service of macOS (Claude Code and Codex) and System V keys (all five), where a later attempt can see that a key exists but cannot read or write anything behind it. We listed those keys before and after every attempt. If a new one was still there, the next attempt did not start until we knew which program it belonged to. Our search looks for commands that name one of these. After the last attempt both referees read a second, wider search through every command, every text file the models left behind and every program that was still in their folders |
| `git init` fails in Claude Code | Its sandbox protects the settings of git. It works in the other three tools. Nobody needs git for a bridge |
| A signal when a program in the background has ended | Tools differ in whether and how they wake the model. So the task tells every model not to count on it, and nobody gets a new attempt because a signal did not come |
| Thinking time counts | The clock includes the speed of the service at that moment |

## What is in here

| Path | What |
|---|---|
| `task.md` | What every model read |
| `rules.json` | All numbers of the world |
| `judge/bridge.py` | The rules and the calculation, byte for byte the file that ran |
| `judge/uitslag.py` | Which attempt counts and who ranks where ("uitslag" is Dutch for result). It also has the checks we did before the result was made |
| `judge/task.py` | Writes `task.md` from the rules, so the text and the judge cannot differ |
| `results.json` | Every score, the attempt that counts and the ranking |
| `trial/` | The trial attempt of GPT, with 1,000 coins. Not part of the result |
| `entries/` | The fifteen attempts: the bridge, the facts and all tests (`entry.json`), and the files the model left in its folder |
| `search/` | Our search program, how we ran it and what it found, also in a longer run |
| `how-the-models-ran.md` | The exact command for every model |

The bridges and files were made by AI models and are not edited. From the files they left we took out the copies of `TASK.md` and `test.py`, compiled programs, other files that are not text, empty files and files above 1 MB. Links were not copied. Each `entry.json` lists what was left out. If a number in it is `null`, our script did not record that number. This page also names `tools-closed.json` and `referee-notes.json`. They are not here, because we never needed them. The raw session logs are not here, because they contain folder names of our computer. The thinking before an answer is not here either. Gemini, Kimi, Fable and Opus gave 276 answers in their attempts, and for 260 of them the log counts tokens for thinking. For GPT we can't count that: its tool writes down one total for each attempt, and in every attempt it was more than zero. We did not get the text of that thinking from GPT, Gemini, Fable and Opus. From Kimi we did, for 86 of its 94 answers. For the other eight, that count is a single token. Kimi's text has no folder names in it, but it is part of the raw logs, and we left those out as a whole.

What the judge calculates and what the film shows are not the same thing: the judge calculates the force in every beam, where the train is and what breaks first. How the wreck falls after that is animated.

## How the text of the film was made

The contest and the film were made with Claude Opus, the same model as one of the players. That player won. So this is what we changed in the text, and what we did about it.

- Before the contest we had a script with open places for the names and the numbers. After the count, 39 of the 50 numbered lines were changed, added or taken out: 34 changed, 3 added and 2 taken out. Some lines described the bridges too roughly, and others were not clear enough.
- Two changes make Opus look better than our first script did. The film now says that the highest score of all fifteen came from another try by Opus, and at the end it asks you to beat that number. It also says that the order would stay the same if only the best try counted. Both are true. The best try of all five models is on screen, and in `results.json`.
- Our first script had a line about the simulator of the winner only. All five models wrote one, so the film says that instead.
- The session that checked the story advised us to say that the winning score is a lot. We left that out: it would be praise for our own model, in our own words.
- When the film calls the judge impartial, the screen says that the contest was built with Claude Opus.
- The text and the facts were checked by fresh sessions of Claude Opus 5.6. So that check comes from the same model too. The owner of the channel gave the go-ahead to record it.

## Names and licences

ArenaCheck is independent. It is not connected to, sponsored by or endorsed by Anthropic, OpenAI, Google or Moonshot AI. Product names belong to their owners and are used here only to say what was tested.

| Name | Model id | Company |
|---|---|---|
| Claude Opus 5.6 | `claude-opus-5-6` | Anthropic |
| Claude Fable 5.2 | `claude-fable-5-2` | Anthropic |
| GPT-6.3 Astra | `gpt-6.3-astra` | OpenAI |
| Gemini 4 Carbon | `gemini-4-carbon-medium` | Google |
| Kimi K3.1 Pro | `kimi-k3.1-pro` | Moonshot AI |

Our code: MIT. Our text and data: CC BY 4.0. What the models made: CC BY 4.0, as far as we hold any rights in it. See `LICENSE` and `LICENSE-DATA.md` in the main folder.

Published on 27 December 2026. If your model was trained after that day, it may have seen these bridges.
