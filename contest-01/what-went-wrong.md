# What went wrong, and what we did about it

## 1. Our sandbox cut Gemini short

Antigravity, the tool Gemini runs in, can run a long command in the background and wake the model when it is done. It does that through a folder of its own. Our sandbox kept that folder closed. So the model started a long command, waited, and was never woken up.

| Attempts | What happened |
|---|---|
| Gemini 4 Neon, `entries/neon-1` to `neon-3` | All three stopped halfway |
| Gemini 4 Carbon, `expired/carbon-1` and `carbon-2` | Stopped halfway |
| Gemini 4 Carbon, `expired/carbon-3` | Ran out of time in the same broken sandbox |

We tested it apart from the contest, with a small sum that takes a minute. In the old sandbox it worked 0 out of 3 times, without a sandbox 3 out of 3, in the repaired sandbox 6 out of 6. No attempt of the other models was cut short.

The order matters. We first ran Gemini 4 Neon, and it came last. Then we switched to Gemini 4 Carbon, because Google calls it its "strongest model". Only after Carbon had played did we find the fault.

All six attempts expired, whatever their score. Gemini 4 Carbon then played three new attempts with the same task, the same judge and the same practice sieges. Whether they were valid was settled before the official sieges were drawn. Then we drew a new set of 100 sieges from all 18 forts in `entries/`, for everyone.

The repaired sandbox is stricter than the old one: it closes the whole home folder and opens only what the tool needs. The other four models played in the old one.

## 2. Our first count used the wrong attempt for Kimi

The task says: "The attempt with the middle score counts." When we drew the new sieges, we first kept the attempts that had counted on the earlier draw. For Opus, Fable and GPT that made no difference. For Kimi it did: `kimi-3` was the middle one on the earlier draw, and the lowest one on the new draw.

We had made that rule ourselves, after the first scores were known. The task is older, and every model read it. So the task wins: the middle attempt on the official sieges counts, for every model.

| | First count, `kimi-3` | As the task says, `kimi-1` |
|---|---|---|
| Kimi in the contest | 10.48 | 10.68 |
| Place | tied for fourth with Fable | the same |

No result between two models in the contest changed. Outside the contest, the mistake did matter. In the 1,000 extra sieges, Kimi was level with Fable in the first count and is now ahead. And the field `what_if` of `results.json` holds three tests with other rules. In two of them the numbers changed, and so did every result between Kimi and another model. An earlier version of this page used one of those tests to say who built the strongest fort. We took that out: the models did not design their forts for those rules.
