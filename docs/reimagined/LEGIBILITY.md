# Legibility: world digest, consequence receipts, threat radar (Batch 2)

> **TL;DR** Three read-only views over state other systems already keep. A daily *Yesterday in the world* mail, a *Market reaction* mail after the player's own hacks, and a *Radar* toolbar screen listing everyone who is after the player. None of them changes world behaviour; none shows what the underlying screens would not.

Contents: [1. Digest](#1-digest) · [2. Receipts](#2-receipts) · [3. Radar](#3-radar) · [4. Leak rules](#4-leak-rules) · [5. Options and tuning](#5-options-and-tuning) · [6. Save data](#6-save-data) · [7. Tests](#7-tests) · [8. Files touched outside `reimagined/legibility/`](#8-files-touched-outside-reimaginedlegibility)

Code: `uplink/src/reimagined/legibility/`. Rules and saved state are engine-free (`legrules.*`,
`tests/reimagined/test_legibility.cpp`, target `ri_legibility_tests`); game glue is
`legibility_game.cpp`; the screen is `radar_interface.cpp`. Ids: slot `RI_SLOT_LEGIBILITY` (33).
Sender of both mails: *Uplink Wire Service*. All text goes through `UT()` (`reimagined.leg.*`).

## 1. Digest

`RI_NOTIFY_LEG_DIGEST` is a recurring notification (every 24 game hours), so old saves pick it up.
It also refuses to run twice within 20 game hours, so a long fast-forward gives one mail, not a
stack. It takes no step during the tutorial (the mail chapters teach mail one message at a time);
the buffer keeps filling and the mail comes afterwards.

What goes into the 24-hour rolling buffer (`RiLegState::events`, at most 64):

| Source | Event | Weight |
|---|---|---|
| Market event `HACK_FOLLOWUP` (the market's answer to a hack, 3 to 6 game hours later) | `FALLOUT`: shares down N% after *a break-in / the theft of its files / ...* | 85 if the player did it, else 50 to 70 |
| `ADMINISTRATION`, `LIQUIDATED`, `RESCUED`, `TAKEOVER_COMPLETED`, `PANIC` | one line each | 80, 90, 55, 45, 70 |
| `BIG_MOVE` (11% on the day, 8% for a company the player holds) | `BIGMOVE` | 30 to 60 |
| `MARKET_WRAP` | the closing index and mood, filler only | 5 |
| Standing with a company changed by 10 or more since the last digest | `STANDING` | 65 to 80 |
| A company's suspicion of the player crossed 25 / 50 / 75 (up), or cooled below 25 | `SUSPICION` | 60 to 70 |
| Federal heat changed band (20 / 40 / 60 / 80), notoriety changed band (every 20) | `FEDS`, `NOTORIETY` | 75 to 87, 55 |
| Trading regulator: a file opened (case count up), a finding, an account suspension | `REGULATOR` | 85 / 88 / 91 |
| C1: first warning sign of a threat, a bounty posted, a planted record | `THREAT` | 88 |
| C7: a ransom case the police joined, marked money on the books | `RANSOM` | 82 |

The last five rows are found by comparing a *snapshot* of the player's relationships (stored in the
save) with the state now, so the digest cannot report something the screens would not (`RiDigestDiff`).

Printing (`RiDigestPick`): events inside the window, merged by (kind, company) with the heavier
one kept, most important first, at most **8 lines**. A day with nothing but the closing wrap sends
**no mail**; with one or two real events the wrap is added as filler up to 3 lines. After sending,
the told events are dropped.

**Only newsworthy days** (balance playtest, `BALANCE.md`): a mail needs at least one line that is
about the player (standing, suspicion, regulator, feds, notoriety, threat, ransom, a big move in
shares the player holds, or the player's own hack when it was too small for a receipt) or a
market-wide failure (administration, liquidation, rescue, panic). Other companies' hack fallout,
big moves and takeovers come along as context but never send a mail on their own; before this the
digest went out on about 29 days a month. No digest is sent before the game start date.

## 2. Receipts

`RiMarket::AddShockObserver` (new, in `market.h`) lets a second listener see every outside shock
before prices move; the trading regulator keeps the single `shockObserver`. For a shock that is
**negative, caused by the player, on a company that trades** the digest notes the hack in a pending
*receipt* (company, kind, sector sentiment, and the prices of the beneficiary and up to three
rivals at that moment). When the market's own follow-up for that company arrives (3 to 6 hours
later: the same moment the follow-up news story appears), the receipt becomes one mail,
*Market reaction: <company>*:

* the price change since the hack (the follow-up's own number: not recomputed, not simulated again),
* "slipped" or "shrugged off" when the move was small (the follow-up news is silent there, the
  receipt is not, since the player did something and deserves an answer),
* the sector if its sentiment fell by 0.005 or more since the hack,
* rivals whose price rose by 0.5% or more since the hack.

Since the balance playtest a receipt is its own mail only when the fall is **5% or more** (`RI_RECEIPT_MIN_FALL`, any kind); a smaller answer (including "slipped" and "shrugged off") is a line in the next digest, which it makes newsworthy. An aggressive player got about 23 receipt mails a month before. Receipts older than 24 hours are dropped. A hack that moves nothing (company suspended, or a
second hack while the first answer is pending) has no receipt.

## 3. Radar

Toolbar button **Radar** (local screen `SCREEN_RI_RADAR`). One row per threat: reason, severity
colour, ETA where the source knows it, and the screen to act on it (click). Sorted by severity,
then known ETA (sooner first), then key. Rows are rebuilt twice a second from `RiRadarFacts`.

| Row | Source | Severity | ETA | Opens |
|---|---|---|---|---|
| Trace | `Connection` trace, only while Trace Tracker runs | traced: critical; V3 seconds left (30 s critical, 2 min high); V2 percent (80 critical, 50 high); V1 imminent | V3 only | Map |
| Company suspects you | market `heat` of 25 or more, five at most | 20-point steps from heat + 10 | none | Stock |
| Warning signs, intrusion, backtrace | C1 threat | signs medium (high from two); strikes critical | intrusion: time left at the firewall's speed | Gateway Monitor |
| Federal agents close | C1 raid, only once the proximity sign or the strike is visible | critical | none | Gateway Monitor |
| Flood | C1 | high | time left | Gateway Monitor |
| Bounty | C1 | high | time it stands | Gateway Monitor |
| Planted conviction | C1 | high | none | Gateway Monitor |
| Federal police | fed heat of 20 or more | by heat | none | Gateway Monitor |
| Trades under review | `RiTrading` cases; findings on file; account suspension | medium (high from two findings); suspension high | "within N d" (rounded up to days, like the portfolio); suspension time left | Stock |
| Ransom case with the police, marked money | C7 | high, medium | none | Gateway Monitor, none |

There are no *outstanding fines with deadlines*: the regulator takes a fine at once (capped at the
balance), so there is nothing to wait for. If fines ever get a due date, add a row to
`RiRadarBuild`; the screen needs nothing else.

The Script Daemon says "new on the radar: ..." (topic `leg.radar`) for a new row of medium
severity or worse; critical rows are urgent. The first look after a load or a new game only learns
what is already there.

## 4. Leak rules

* The digest's market lines are the ones the news already prints (follow-up stories need a 1.5%
  fall; so does the digest unless the player did it). An unattributed hack is *"X shares fell N%
  after a break-in"*: no attacker, no hint.
* The player's own hacks are named as the player's (they know). The world does not attribute them
  (`identified` is false everywhere today); if a future change makes it true, the digest still says
  the same thing.
* Regulator lines use what the portfolio page already shows: the count of trades under review and
  "within three days", findings and the suspension. Nothing about taint, chance or reviewers.
* C1: the attacker label is `RiDefenseAttackerLabel()` (an unknown party until traced); the strike
  kind is hidden until it starts, except a raid, which is announced only after the Motion Sensor's
  proximity sign. No exact strike time is shown.
* The trace row needs a running Trace Tracker and shows no more than its version would.
* The digest never fires during the tutorial and is off with the option or the radar's toggle.

## 5. Options and tuning

* Game option `game_world_digest` (1 by default, listed in the game options): the default for agents
  who never touched the setting.
* **Daily digest mail** on the radar: per agent, saved. Overrides the option.
* Constants in `legrules.h`: window 24 h, 8 lines, 3 minimum, 64 events, 8 receipts of 24 h. Row
  thresholds are in `RiRadarBuild`. No tunables in `data/` yet: nothing here changes behaviour, so
  nothing needs balancing; the pacing smoke is unchanged.

## 6. Save data

Extension block `LEG.state` v1 (`RiLegState::Save/Load`): last digest hour, setting, mails sent,
the event buffer, the snapshot, the pending receipts. Truncated blocks fail the load (the rest of
the save still loads with defaults, see `SAVES.md`).

## 7. Tests

* `ri_legibility_tests`: merging, ranking, the cap and the window, the quiet-day rule, every diff
  rule and its thresholds, save/load round trip and truncation, radar sorting and durations.
* `features` smoke (`RiLegibilitySelfTest`): one event of every kind printed with key strings,
  the leak rule (an unattributed hack names nobody), the forced digest and the quiet day, the
  setting, a receipt through the real shock observer and follow-up (one mail, event noted as the
  player's), every radar row state on a synthetic world (all trace versions, signs, intrusion,
  backtrace, raid, flood, bounty, frame, feds, regulator, ransom), no row for a trace without a
  tracker, no raid before its sign, the real screen (every row opens its screen and returns, the
  digest toggle, the empty state, no buttons left behind), the real state collected, and the save
  round trip. `feat-radar.png` is the screenshot.

## 8. Files touched outside `reimagined/legibility/`

`core/ids.h` (slot 33), `market/market.h` and `market.cpp` (`AddShockObserver`, `ReImagined:`
comments), `options/options.cpp` (`game_world_digest`), `smoketest/smoketest.cpp` (self test and
screenshot), `tests/reimagined/CMakeLists.txt`, `data/manual/legibility.json`, `docs/OWNERSHIP.md`.
