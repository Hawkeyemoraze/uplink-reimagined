# Economy pacing (Batch 4)

Recurring money sinks, a fixer, front companies and employer chains. They give the mid and late
game something to spend on and steady work that is not the BBS grind.

Code: `uplink/src/reimagined/economy/`. Data: `uplink/content/data/economy/` (`base.json`,
`chains.json`), the fixer contact in `data/contacts/econ.json`, the difficulty knob in
`data/difficulty/econ.json`, and manual topics in `data/manual/economy.json`.
Pure rules (`econrules.*`) have no game dependency and are covered by `ri_econ_tests`.

The player sees all of it on the **Accounts** screen (HUD button, `SCREEN_RI_ECON`).

## 4.1 Recurring sinks: line plan and redundant uplinks

| Line plan | Weekly | Remote copy speed | Flood shield | Latency |
|---|---|---|---|---|
| Standard line (free, included in the gateway rental) | 0 | 1.0 | 0 | 1.00 |
| Business line | 600 | 1.3 | 15% | 0.90 |
| Fibre | 1,800 | 1.7 | 25% | 0.75 |
| Dedicated backbone | 5,000 | 2.2 | 35% | 0.60 |

| Redundant uplinks | Weekly | Flood shield | Reroute window |
|---|---|---|---|
| 0 | 0 | 0 | x1.0 |
| 1 | 900 | 25% | x1.5 |
| 2 | 2,400 | 45% | x2.0 |

Effects:
- **Remote copy** (hardware `RiHwCopyTicks`, remote path): ticks x `(1 - share) + share / speed`, with
  `network_share` 0.7. Fibre takes 1000 ticks to 712.
- **Flood** (C1 defence `RiDefenseBandwidthFactor`): plan and uplink shields combine as
  `1 - (1-a)(1-b)`, capped at `flood_shield_max` 75%. That share of the lost bandwidth is given back.
- **Bounce latency** (`bounce_game.cpp`): the latency penalty is multiplied by the plan's latency.
- **Reroute window** (`bounce_game.cpp`): multiplied by the uplinks' reroute factor.

Bills: every 7 days a bill mail from `internal@Uplink.net` lists the plan and uplinks for the week.
The amount is the weekly cost times the `econ_bills` difficulty knob. It is collected `due_days`
(3) later. If the balance is short, nothing is taken and the service **degrades** one step: an
uplink is dropped first, then the plan goes down a tier, and the amount is kept as arrears. The
next upgrade settles the arrears first (or is refused if the account cannot cover them), so a
bounced bill is never a free week. The player is never locked out, and the standard line is
always free. Upgrades take effect at once. The bill charges the best service
used during the week, so downgrading just before the bill does not dodge it.

## 4.2 The fixer: Corvin Hale

Introduced by mail once the player reaches rating 3. Offers arrive by mail every 48 hours and
last 48 hours. Each offer passed over in a row (declined, or left to expire) stretches the wait to
2x, 3x, up to `ignored_backoff_max` (4) times `offer_every_hours`; taking a job resets it. Without
this a player who never wanted his work got about 10 offer mails a month (`BALANCE.md`). The player accepts or declines on the phone (contact `econ.fixer`) or on the
Accounts screen.

| Tier | Rating | Gross pay x board | Cut |
|---|---|---|---|
| errands | 3 | 1.45 | 15% |
| jobs | 6 | 1.60 | 15% |
| specials | 9 | 1.75 | 15% |

- Net pay = gross x the offer's own `pay` x (1 - cut), **capped at `pay_cap` 1.5x** the board rate.
  The cut drops 0.5% per finished job, at most 5%.
- An offer names a board mission entry (`stealfile`, `changeaccount`, ...). Accepting generates the
  real board mission, scales its pay, adds a timer (`hours`) and gives it straight to the player.
  `dirty` pays that share of the fee again as C8 dirty money. `tool` requires a program
  in the player's memory before he offers it.
- He goes **quiet** while fed heat is at or above `quiet_fed_heat` (90). Finished and failed jobs
  are counted; the next offer comes `offer_every_hours` after the job ends.
- Offers are data-defined; mods add or replace them by `id`.

## 4.3 Front companies

Two ways in:
- **Stake** from the Stock screen's trade page ("Make it a front"): buys
  `max(stake_min / price, 1)` shares through the normal trading code, plus a 5,000 setup fee.
- **Shell** from the Accounts screen: 120,000, then 1,500 a week. No market exposure.

Weekly settlement (statement mail from Pell & Mercer):
- `health = life factor x clamp(price / 30-day average, 0.6, 1.4)`. Life factors: stable 1.0,
  expanding 1.25, defensive 0.8, ruthless 0.9, investigated 0.4, distressed / administration /
  defunct 0.
- Income `stake value x 1.5% x health`. A distressed company costs 0.4% of the stake a week,
  administration 0.6%.
- A front is lost when the company is defunct or the player sold below half the stake.

Laundering (front page on the Accounts screen): dirty money is pushed into C8's pending tumbler
batches (`RiDirtyGetLedger`) and settles in 24 hours. Fee 7% (shell 5%), daily cap 20,000 (shell
40,000). Blocked while the company is in administration or defunct. Laundering through an
**investigated** front adds 6 fed heat.

Regulator risk: trades in a company the player uses as a front are 1.5x more likely to be flagged
when the trading regulator reviews them (`RiTradingGet().riskFn`). At most 3 fronts.

## 4.4 Employer chains

A chain is a named employer with 5 to 8 stages. Rolled once a day (chance `daily_chance`
0.15) when no chain is running, the player meets `rating_min`, and the cooldown (10 days after the
last chain) is over. Each chain runs once per profile.

- The intro mail names the character. Stage 1 is posted on the BBS under the employer's name.
- Each later stage goes straight to the player's mission list with a timer (`hours`) and a brief
  mail. Pay rises by `pay_step` per stage on top of the stage's own `pay`.
- Trust: from stage `intel_from` the brief has a link to the target; from `code_from`, its admin
  code.
- A failed or expired stage ends the chain (outcome `failed`).
- Endings (data-defined):
  - **loyal**: the last stage pays a bonus (`bonus` x everything paid), standing with the employer.
  - **betrayal**: with `betray_chance`, the employer turns on the player after the last stage
    (no bonus, fed heat `betray_heat`, heat with the employer); otherwise it ends as loyal.
  - **choice**: after the last stage, the rival's counter-offer arrives. Taking it pays
    more (dirty) and costs standing with the employer; ignoring it pays the loyalty bonus.

Shipped:

| Chain | Flavour | Rating | Stages | Ending |
|---|---|---|---|---|
| Glasshouse (Miriam Ashdown) | corporate espionage against a rival | 5 | 6 | choice |
| Lantern (Tomas Varela, Media) | vigilante, against a shady company | 3 | 5 | loyal |

Outcomes are recorded as `id:loyal`, `id:rival`, `id:betrayed`, `id:failed` or `id:abandoned`.

## Balance

Reference players (`pacing` in `base.json`): mid game earns 12,000 a week and pays 424 a week in
power (HARDWARE.md, ZION at quarter load); late game earns 50,000.

Weekly line cost as a share of mid / late income:

| | +0 uplinks | +1 | +2 |
|---|---|---|---|
| Standard | 0 | 900 (8% / 2%) | 2,400 (20% / 5%) |
| Business | 600 (5% / 1%) | 1,500 (12% / 3%) | 3,000 (25% / 6%) |
| Fibre | 1,800 (15% / 4%) | 2,700 (22% / 5%) | 4,200 (35% / 8%) |
| Backbone | 5,000 (42% / 10%) | 5,900 (49% / 12%) | 7,400 (62% / 15%) |

12-week pacing run (`pacing` smoke, two virtual mid-game agents on the real market; one run, the
world is random, so the front figures move by several thousand between runs):

| | Cash | In fronts | Total |
|---|---|---|---|
| Sinks off | 238,912 | 0 | 238,912 |
| Sinks on (business line, 2 fronts) | 155,479 | 88,240 | 243,719 |

Line bills were 7,200 over the 12 weeks, and front income was 14,154. Sinks drain cash a mid-game
agent would otherwise sit on, and fronts pay back slowly, with market risk. The pacing smoke
asserts that the mid-game line drain is between 2% and 15% of income, that the best service is at
most 20% of a late-game income, and that fixer net pay on real board contracts stays within the cap.

## Saves

Extension chunk blocks, slot `RI_SLOT_ECON` (34), version 1:

| Block | Holds |
|---|---|
| `ECON.bills` | plan, uplinks, the week's billed service, next bill and due hour, amount, times degraded, total paid, arrears |
| `ECON.fixer` | introduced, jobs done, current offer, accepted mission, next offer hour |
| `ECON.fronts` | fronts (company, shell name, shares, stake, laundered today), settlement hour |
| `ECON.chains` | running chain and stage, done list, outcomes, cooldown, next roll |

Old saves load with everything at the defaults (standard line, no fixer, no fronts).

## Tests

- `ri_econ_tests` (unit): rules, tuning merge, save round trips.
- Smoke `economy`: bills (paid, unpaid and degraded), all four effects, the fixer (intro, offer,
  job, pay), fronts (stake, shell, settlement, laundering, regulator risk), the Glasshouse chain from
  the BBS to its choice ending (across a save / log out / load), and the Accounts screen.
  Quiet-at-max-heat, laundering blocks and the chain rules (eligibility, pay steps,
  bonus) are covered by `ri_econ_tests`. See `SMOKE_TESTS.md`.
- Smoke `pacing`: the balance report above.
