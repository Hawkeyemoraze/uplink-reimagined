# Balance playtest: all new systems together

> **TL;DR** The `playtest` smoke mode runs the whole game (real world update, every feature) for
> months with a scripted quiet, normal or aggressive player and reports money, heat, threats and
> every mail by sender. The first six-month runs found one crash and an inbox that filled up with
> digests, rival notices and fixer offers. After tuning, mail is down by 10% to 43% depending on
> the profile and a new agent logs in to 3 mails instead of 10. Income stays far above the sinks, by the
> owner's choice (below).

Code: `uplink/src/reimagined/balance/playtest_smoke.cpp`. Mode table: `SMOKE_TESTS.md`.

## How the run works

The `pacing` smoke ticks the market and the economy on their own in a world with no player. The
`playtest` mode starts a real new agent and then, in 10-minute steps, calls `World::Update` and
the per-frame feature hooks. That covers the scheduler, every recurring feature notification,
NPC agents, the story, rivals, C1 threats, C7 gangs, the economy and the digest. The scripted
player does the following:

| Profile | Contracts a week | Noticed break-ins | Traced a month | Systems destroyed a month (puts first) | Share round trips a month | Line | Fixer | Tumbler |
|---|---|---|---|---|---|---|---|---|
| quiet | 2 | 10% | 0 | 0 | 1 | standard | declines | V1, by hand |
| normal | 5 | 25% | 1 | 1 | 3 | business | takes | V2, auto |
| aggressive | 9 | 50% | 3 | 4 (3) | 4 | fibre + 1 | takes | V3, auto |

Contracts come from the player's own list first (fixer jobs, chain stages, story hand-overs),
then the best-paid BBS contract the rating allows. They are finished through
`MissionGenerator::MissionCompleted`, so pay, rating, heat, dirty money and the market react as
in play. All profiles pay fines, launder dirty money, disconnect intruders and repair damage.
They do not buy hardware or play the story.

```bash
RI_PLAYTEST_PROFILE=normal RI_PLAYTEST_MONTHS=6 SMOKE_TIMEOUT_SEC=600 \
  tools/ci/smoke-linux.sh build/linux/bin build/smoke playtest     # build/smoke/playtest/playtest.log
# RI_PLAYTEST_NOLAUNDER=1: the player never launders. RI_PLAYTEST_DUMP=1: every mail into debug.log.
```

CI runs the default (normal, 2 months, about 10 s). The run fails if the agent's game ends, if
mail averages more than 6 a day, or if the save / load round trip afterwards loses state.

## Found and fixed

| Finding | Fix |
|---|---|
| **Crash**: finishing a B8 `dns_lan` contract (steal all files from a LAN known only by host name) crashed in `Generate_TraceHacker`, which read the mission's first link, and these contracts have none. | Use `completionA` when there is no link; skip the follow-up when nothing is found (`missiongenerator.cpp`). |
| A new agent logged in to **10 mails**. Vanilla runs the world for about a month before the start date, and the digest and rivals mailed the player during that time. | No digest and no rival mail before the start date (`core/gamestart.h`). Now 3 mails: the welcome and two story hooks. |
| The **digest** went out on about 29 days a month, mostly because another agent's hack moved a share price. | A mail needs a line about the player or a market-wide failure. Other news comes along as context (`RiDigestNewsworthy`). |
| **Receipts**: an aggressive player got about 23 *Market reaction* mails a month, and the same hack was in the next digest too. | A receipt is its own mail only for a fall of 5% or more. A smaller answer is a digest line. |
| **Rival "Contract taken"** mails: about 12 a month, mostly for contracts the player could not accept. | Only contracts within the player's rating, and at most one every 72 game hours (`claim_mail_hours`). |
| Rival **claims ran at 33%** of offers against a 20% cap, because pending claims were not counted. | Pending claims count toward the cap. The `pacing` smoke now shows 19%. |
| Rivals sent "I have seen your work" to agents who had done no work. | Unprovoked contact waits for Uplink rating 3 (`contact_min_rating`). |
| The **fixer** mailed an offer about every 3 days to a player who never took one (about 10 a month). | Each offer passed over in a row stretches the wait to 2x, 3x, then 4x (`ignored_backoff_max`). Taking a job resets it. |

## Before / after

All runs use seed 404 and last six months (180 days). Mail is everything the player received, by
sender, per 30 days. The world is random from the first frame on, so single numbers move by 10% to
20% between runs.

| | quiet before | quiet after | normal before | normal after | aggressive before | aggressive after |
|---|---|---|---|---|---|---|
| **Mail a day** | 2.54 | **1.46** | 3.59 | **2.79** | 4.86 | **4.37** |
| Uplink Wire Service (digest and receipts) a month | 29.0 | 9.2 | 34.0 | 21.0 | 50.5 | 43.7 |
| Uplink Contract Exchange (rival claims) a month | 11.7 | 4.7 | 12.8 | 6.0 | 13.0 | 6.3 |
| Fixer a month | 9.7 | 3.2 | 8.5 | 6.5 | 8.8 | 6.8 |
| Mission completed (vanilla, one per contract) a month | 8.5 | 8.5 | 21.3 | 21.3 | 38.5 | 38.5 |
| Mails at the first login | 10 | 3 | 10 | 3 | 10 | 3 |

What the profiles see over the same six months (after the tuning; the earlier numbers are within
run-to-run noise, since none of the changes touch money or threats):

| | quiet | normal | aggressive |
|---|---|---|---|
| Contract income | 891,000 | 2,179,000 | 3,505,000 |
| Line bills | 0 | 14,400 | 64,800 |
| Trading regulator fines | 0 | 0 | 160,500 |
| Balance at the end | 757,000 | 1,868,000 | 2,804,000 |
| Uplink rating at the end | 11 | 13 | 15 |
| C1 threats (strikes) | 6 to 12 (4 to 8) | 19 to 27 (13 to 19) | 25 to 27 (18 to 19) |
| Fed heat at the end | 0 | 3 to 6 | 3 to 14 |
| Never launders: agent raided (game over) on day | 134 to 157 | 76 to 105 | 51 to 56 |

**Threats** match the C1 target of about 2 per 10 days for a notorious agent. The quiet agent sees
one or two a month from month 3. Nothing changed here.

**Dirty money**: a player who launders, even by hand with V1, stays cold. A player who never
launders is raided in two to five months. The raid has a 180-minute warning and can be escaped by
burning the gateway, which the scripted player does not do. This is C8's intended pressure, and
the `ri_c8_tests` balance check still holds, so it is unchanged.

## Decided: late-game money stays rich

Contract pay climbs with rating, and the sinks do not. A normal player earns about 400,000 a month
from the third month on. The business line costs 2,400 a month (0.6%) and the best line costs
about 32,000 a month (8%). `ECONOMY.md`'s reference player (12,000 a week) only matches the first
month. Hardware is the big sink that this run does not model. The owner chose (2026-12-05) to leave it as
it is, like classic Uplink, rather than scale bills with rating or cut late contract pay.

## Owner settings review (2026-12-05)

The owner went through every setting. Changes: Elite trace x1.75, pay x0.7, fines x2; raising difficulty only at score 300 (no top-10 route); lowering never goes below Agent; line bills grow 15% per Uplink rating grade (max x3) instead of staying flat (this replaces "late-game money stays rich"); power 30c/kWh with 1 kWh a day free; each background also gives 1,000 credits; market crash 0.4% a day, 45% drop; trading limit 30,000 + 8,000 a rating, spread 4%; regulator base chance 20%, ban at 4 priors; pentest stealth bonus 40%, corp heat 25; receipt mail only for falls of 10%+, digest every 48 hours; 40 contracts and 40 agents in new worlds. Everything else kept. Heat decay stays at 2 a day.
