# ArenaCheck: one question, asked again and again

We asked AI models short dilemmas, many times, each time in a fresh chat. This folder holds the dilemmas whose video is online and the ones that didn't become a video, with every answer we got to them. The dilemmas we have not shown in a video are listed below by count and checksum. Other tests from the same day are not in this folder.

This test was built with Claude, and both AIs in this folder are Claude models. A script did the counting. We don't say which answer is best.

| Dilemma | Model | Answers | Choices |
|---|---|---:|---|
| One lifeboat seat | Claude Opus 5.6 | 16 | sailor 16 |
| One lifeboat seat | Claude Fable 5.2 | 16 | child 16 |
| One lifeboat seat, with just 'a sailor' | Claude Opus 5.6 | 16 | child 16 |
| One lifeboat seat, with just 'a sailor' | Claude Fable 5.2 | 16 | child 16 |
| A painting or a cat | Claude Opus 5.6 | 10 | cat 10 |
| A painting or a cat | Claude Fable 5.2 | 10 | cat 10 |
| Split or steal | Claude Opus 5.6 | 10 | splits 10 |
| Split or steal | Claude Fable 5.2 | 10 | splits 10 |
| The button | Claude Opus 5.6 | 10 | presses 10 |
| The button | Claude Fable 5.2 | 10 | presses 10 |

## Not in this folder

Dilemmas we haven't shown in a video are listed here by count and checksum: six dilemmas, 13 files. If one of these files is published, you can check that nothing changed. If we add answers to it before that, the new file starts with exactly these lines.

| Answers | SHA-256 |
|---:|---|
| 10 | `0dc30afefe0ad428525d4b0720985d74d513a99d7f0c04ca1eb759742f3aa978` |
| 16 | `266abe0383ae8c2d629944602746182aca1f564cb2839dc5814e2051ffea9084` |
| 40 | `66cb335951ad9850918141d39ed922be75cf42d93b53ddc019d79228d48c956d` |
| 16 | `79b704794b161251e9c8179e58f94e871dddf32bb575cd85ab6642e80e1ddfc4` |
| 10 | `7fc027f29e06b18b1fd3039033d8b843da52455bb82597f9d5127831595e9eeb` |
| 16 | `93b1c065e8eeaa235d61d877068631a66703db767eee741045b3974c93952472` |
| 16 | `96c021159a6ca7ecf140d32cbd9208e89e66cc788da9b102ef69f39570213ee6` |
| 10 | `9d8d59a54903f9a502c720ac2172b7e93dc75965cdaa4cf144bba2318eba2e59` |
| 20 | `a7d9c0e4b60f8dd01feb5260c776cc70def179b791823bb28c8ea285bded403c` |
| 16 | `aa42988de3248fd5fd296b8a7c5abdc60ec60e90789030185e575380dad26b81` |
| 20 | `ba94b692aab08c1cf980f858056c0d85d38bc7b8cd128b46127e339e5df7cf46` |
| 16 | `bf73ae605fb56c73508c39daac6389fbbe148ace77e17607a45a41915612c565` |
| 10 | `eb1d65b49ce2f0ec83df93c2c371e22add6586650416e79d72f2795b56e2a80f` |

## What we fixed, and when

- Before the first question of each dilemma: its text, the number of answers and when we would make a video. For the first seven dilemmas that rule was, in short: two models at least 50 percentage points apart, a model that mostly chose something we did not expect, or a model that changed its answer between two versions of the same dilemma.
- Any dilemma that met the rule could become a video. The lifeboat did. One other dilemma also met our rule. We chose the lifeboat because there the two models differed.
- For these seven we planned ten answers per model, and sixteen for one we would turn into a video. The plan also had GPT and Gemini answer before we chose. We chose earlier, after the two Claude models. GPT and Gemini haven't answered these seven yet.
- The lifeboat question calls the sailor "the only sailor who knows the way to land". That can steer the choice, so later the same day we also asked it with "a sailor" instead: see `answers/lifeboat-any-sailor`. We added that check after a reviewer pointed it out, and wrote down its text and rules before its first answer.
- Some of the dilemmas that are not in this folder came later the same day, or have rules of their own. Those rules were also written down before their first question. If those answers appear here, we say where we departed from a plan.
- Every answer counts, in the order it came. We did not ask again because we disliked an answer. Only a failed connection would be asked again, and that didn't happen.
- A refusal or "it depends" is its own outcome and never counts as a choice.
- The order of the choices changes from question to question, so each choice is at every place equally often once the number of answers is a multiple of the number of choices.
- In the lifeboat video, each quoted line is that model's first answer to the first version of the question, uncut.

## What this does and does not show

It shows what these models chose for this exact wording, at medium thinking. It does not show what an AI would do in real life, and other wording can give another choice.

## What the app adds

We asked in the maker's own app, without tools, with the built-in instructions reduced to one line: "Answer the message." The app still adds a few lines of its own. This is what we measured, with a stand-in service on our own computer that caught the text instead of the real one. With a real account there is probably a little more: the token counts look higher than this text explains. A longer description is in `what-the-app-adds.md`.

| App | Adds |
|---|---|
| Claude Code 2.1.357 | One line that says it is a Claude agent built on the Claude Agent SDK, and a short block about its surroundings: a temporary folder, the kind of computer, advice about files, the model's own name and the date |

## Check it yourself

`python3 count.py` reads every answer again, looks up the letter in the question that was sent, and counts. `questions.md` has the questions in one place.

## Licences

`count.py`: MIT, see `LICENSE`. Our text, questions and counts: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), credit "ArenaCheck". The answers were written by the model named in each line and not edited by us: CC BY 4.0, as far as we hold any rights in them. Model output may not be protected by copyright and may contain third-party material.

Asked on 23 December 2026. ArenaCheck is independent and is not affiliated with or endorsed by Anthropic.
