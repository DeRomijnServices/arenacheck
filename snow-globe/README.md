# Snow globe: Claude Opus 5.6 and Claude Opus 5.5

**There is no winner, and there will be no YouTube Short about this test. The two globes looked too much alike.**

We asked both models the same thing: design a snow globe with a tiny city, built from loose blocks. We planned to shake both globes in the same way and see which tower stays up longer. We did not get that far.

## What happened

| | |
|---|---|
| Date | 27 December 2026 |
| Models | Claude Opus 5.6 and Claude Opus 5.5, both at medium effort, in Claude Code 2.1.358 |
| Tries | One each. Both answers were valid |
| Globe A | Claude Opus 5.6 |
| Globe B | Claude Opus 5.5 |
| Shaken | No, so there is no winner |

A script drew by lot which model was A, which was B, and who was asked first.

## Why there is no Short

Before we asked either model, we fixed this rule: at least two of three viewers must call the globes clearly different. If not, we make no Short, we do not shake, and we do not ask again.

The viewers were three fresh AI sessions, all Claude Opus 5.6, the same model as one of the two designers. Each saw three pairs of globes without names: our two globes, and two control pairs from other work. For each pair we asked, in Dutch, whether an ordinary viewer on a phone would find them clearly different, a bit different or alike. A viewer counted only if they called one control pair, chosen in advance, more different than the other. All three did. They also had our general studio instructions, which say nothing about this test.

| Viewer | Globe A and globe B |
|---|---|
| 1 | a bit different |
| 2 | a bit different |
| 3 | a bit different |

## Good to know

- Claude Opus 5.6, one of the two, also built and checked this test. The rules were fixed before either model was asked.
- One try each, so this does not show which model is better.
- Claude Code, the program we used, adds some text of its own. Part of it tells each model its name, its ID and its knowledge cutoff. In a test run of the program, without asking a model, the rest of the request text and settings was the same for both, apart from the model ID and random names and numbers that are new at every start.

## Files

- `prompt.txt`: what we asked, word for word. Both models also got one short instruction from us: "Answer the message."
- `globe-a-opus-5.6.txt` and `globe-b-opus-5.5.txt`: the full answers
- `globe-a-opus-5.6.png` and `globe-b-opus-5.5.png`: the globes as the viewers saw them

## License

Our text, the prompt and the pictures: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), credit "ArenaCheck". The two answers and the designs in the pictures were made by the models: CC BY 4.0, as far as we hold any rights in them.
