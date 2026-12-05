# The living market and the reactive world (B4 + B5)

> **TL;DR** Living stock market (B5) plus random events (B4). Simulation is pure C++ in `reimagined/market/`; hacks move prices (3) and contract supply follows valuation (4). Other features should use the world-state API (8). Sections 6-7 cover scheduler and save data; 9 lists edits to original files.

Contents: [1. Goals](#1-goals) · [2. The simulation](#2-the-simulation) · [3. Reactive world (B5): hacks move markets](#3-reactive-world-b5-hacks-move-markets) · [4. Contracts follow the market](#4-contracts-follow-the-market) · [5. Random events, encounters and mysteries (B4)](#5-random-events-encounters-and-mysteries-b4) · [6. Scheduler](#6-scheduler) · [7. Save data](#7-save-data) · [8. World-state API (for C1, Script Daemon, others)](#8-world-state-api-for-c1-script-daemon-others) · [9. Files touched outside reimagined/](#9-files-touched-outside-reimagined) · [10. Delivery](#10-delivery)

Design for work order task W3-2. Owner's direction (DESIGN_NOTES, 2026-12-04): *a very
detailed, living, breathing stock market that is tied heavily into what contracts you
can get, as a reaction to company valuation, news and company "lifestyle"*.

Code: `uplink/src/reimagined/market/` (simulation, pure C++), `reimagined/world/`
(game glue, world-state API), `reimagined/events/` (B4 random events and mysteries).
Tests: `tests/reimagined/test_market.cpp` (`ri_b5_tests`).

## 1. Goals

1. Every listed company has a share price that moves every game hour for reasons the
   player can read: its own fundamentals, its sector, the whole market, news, and what
   hackers (the player and NPC agents) do to it.
2. The job board is a mirror of the market. Who is hiring, for what kind of job, and
   for how much follows from each company's valuation, recent news and current
   behaviour ("lifestyle").
3. What the player does has lasting effects: a hack is reported, the stock reacts, the
   victim changes behaviour, rivals move in, and a company that takes enough damage
   goes into administration and can be liquidated for good.
4. The world also moves on its own (B4): random events, odd emails, and side-mysteries
   with clues spread over news and email.
5. Other features can read and feed the world state (C1 rival attacks, Script Daemon
   commentary) through a small API, without touching this code.

Non-goals for this task: a new trading UI on the Stock Market server (the existing
buy/sell screens keep working with live prices; a richer market monitor screen is a
follow-up PR), derivatives or short selling, and changes to how mission *targets* are
chosen inside `missiongenerator.cpp` (owned by W3-1).

## 2. The simulation

### 2.1 What is simulated

All companies in the world except `Player`, `Uplink` and `Government` and unlisted
shells (`COMPANYTYPE_UNKNOWN`). Plot companies (ARC, Arunmor, Darwin Research
Associates) are listed and move, but are *protected*: they cannot become insolvent, so
the story can never lose a company it needs.

Each company record holds:

| Group | Fields |
|---|---|
| Identity | name, **sector** (Technology, Finance, Biotech, Industrial, Defence, Media, Energy, Consumer), up to 3 **rivals** in the same sector |
| Fundamentals | fair value per share, cash runway (months), annual growth, security reputation (0-100), public image (-100..100), research pipeline (0-100) |
| Market | live price, day open, momentum, volatility, sentiment, 72 hourly prices, 120 daily closes, all-time high/low |
| Behaviour | **lifestyle** state and days in that state, analyst rating, next earnings date |
| Player | standing with the player (-100..100), "heat" (how much it suspects/blames the player) |

Market-wide: a composite index (UPLX), a bull/bear regime, one sentiment value per
sector, a panic level (fed by story events such as a Revelation outbreak), and a
deterministic random generator whose state is saved, so a loaded game continues the
same sequence.

### 2.2 Price movement (every game hour)

```
log return = reversion x ln(fair / price)        pull toward fundamentals
           + beta x market return                the whole market's hour
           + sector return                       the sector's hour
           + momentum                            trends persist for a while
           + news impulse                        queued shocks, released over hours
           + volatility x noise                  volatility clusters after shocks
```

Fair value drifts with annual growth and is changed permanently by fundamental events
(research stolen, data destroyed, mainframe lost). Sentiment and volatility decay back
to normal over days. Prices never go below 1c while a company is listed.

Prices are stored as fractions; the game shows whole credits. To give them room to
move, share prices are multiplied by 10 when a profile first meets the market (a 20c
share becomes 200c) and the player's existing holdings are consolidated 10:1, so their
value is unchanged (rounded up in the player's favour, with an explanatory email).

### 2.3 Calendar events (the market's own life)

- **Earnings**: each company reports every 30 days (staggered). The surprise comes from
  hidden fundamentals; beats and misses move the price and can change the lifestyle.
- **Analyst ratings**: Buy / Hold / Sell, revised when price and fair value diverge.
- **Regime**: the market switches between bull, flat and bear phases lasting weeks.
- **Sector news**: regulation, breakthroughs, supply problems, moving a whole sector.
- **Corporate events**: profit warnings, product launches, executive departures,
  takeover approaches from a strong rival toward a weak one, dividends to shareholders
  (the player gets paid for shares held in healthy companies).

### 2.4 Lifestyle: how a company is behaving

| State | Enters when | Behaviour |
|---|---|---|
| **Expanding** | strong price trend, good earnings, cash rich | hires often, pays above rate, wants rivals' research |
| **Stable** | default | ordinary mix of work |
| **Defensive** | recently hacked or robbed | wants intruders traced, pays for intelligence, fewer attacks |
| **Ruthless** | under pressure with low alignment, or locked in a rivalry | sabotage, framing, removing people and machines |
| **Distressed** | price far below its 30-day level, low cash | hires rarely, pays less, but posts desperate high-pay sabotage and fraud jobs |
| **Under investigation** | scandal (executive arrested, fraud exposed) | records altered, evidence destroyed, witnesses removed |
| **In administration** | cash runway gone after heavy damage | trading suspended, no contracts, 3 to 7 days to be rescued or liquidated |
| **Defunct** | liquidated | delisted, shares worthless, never hires again, rivals take its market |

States change with hysteresis (minimum days in a state) so the board does not flicker.
Banks are always rescued rather than liquidated (the player's accounts stay safe), but
their shares can still collapse.

## 3. Reactive world (B5): hacks move markets

Hooks in `consequencegenerator.cpp`, `newsgenerator.cpp` and `computer.cpp`'s existing
calls feed the market. It does not matter who did it: NPC agents completing jobs move
prices too, so the world is alive without the player.

| What happened | Price | Lasting effect | Others |
|---|---|---|---|
| Break-in noticed | -2 to -6%, worse for repeats in a month | security reputation down, Defensive | sector dips slightly |
| All research / customer files stolen | -5 to -12% | research pipeline down | the employer who ordered it gains |
| All files deleted | -8 to -15% | fair value down | rivals gain |
| System shut down | -12 to -20% | cash runway down | rivals gain |
| System destroyed with its data | -25 to -45% | fair value and runway hit hard; repeated hits lead to administration | rivals gain, sector fear |
| Executive arrested | -6 to -15% | Under investigation | |
| Bank fraud (account changed) | bank -3 to -8% | security reputation down | |
| Revelation spreading | market-wide panic, growing with infected systems | | all sectors |

Each event queues a **follow-up news story** a few hours later ("Shares in X fall 14%
after break-in"), and big moves get their own headlines. Insolvency, rescue and
liquidation are reported and stay true for the rest of the profile: delisted companies
show as such on the Stock Market, their open contracts are withdrawn, shareholders
(including the player) are wiped out, and each rival's fair value rises.

### Player standing and notoriety

- **Standing** per company rises when the player completes its contracts and falls when
  the player is *traced* attacking it. Low standing means that company stops offering
  the player work; high standing brings better pay.
- **Heat** per company rises with every noticed attack on it, whether or not the player
  was identified, and decays over weeks.
- **Notoriety** (0-100) is the world's overall awareness of the player: it rises with
  exposed hacks, market damage traced to the player and news coverage, and decays
  slowly. C1 uses it to scale how often rivals and agencies strike back.

## 4. Contracts follow the market

`reimagined/market/contracts.h` is the one place mission code asks the market questions.
Random BBS contracts come from the mission registry (D2-c); the market registers a weight hook, a
payment hook and a "posted" observer with `reimagined/missions/missionhooks.h`, so the mission code is
not edited at all.

1. **Who is hiring.** The employer is drawn with weight
   `activity(lifestyle) x cash health x size x standing with the player`.
   Expanding companies fill the board; distressed ones post rarely; companies in
   administration or defunct never post.
2. **What they want.** The rolled mission type is re-rolled against the employer's
   *needs* for its lifestyle (table in §2.4), restricted to types the player's rating
   already unlocks, so the market never hands out work above the player's level.
3. **What they pay.** Payment is scaled between 0.6x and 1.8x by valuation (large,
   cash-rich companies pay more), lifestyle, urgency and standing. The BBS "why so much
   money?" answer explains the market reason in plain words.
4. **Market-driven contracts.** Some market events post a specific job at once: a
   takeover battle produces sabotage against the target, an earnings beat makes rivals
   want the winner's research, a scandal produces record changes. These use the
   existing public `Generate_*` functions with a chosen employer and target.
5. **Feedback.** Completing a contract feeds §3 (the victim falls, the employer rises),
   which changes lifestyles, which changes the next contracts.

Data-defined mission types get the same treatment: their `MISSION_*` number picks the need column
(unknown numbers count as a normal need of 1).

## 5. Random events, encounters and mysteries (B4)

Framework in `reimagined/events/`, driven by a daily roll scaled by game progress:

- **World events** with market impact: sector crackdowns, outages, strikes, recalls,
  executive scandals, data-centre fires, sudden rallies.
- **Encounters** by email: an anonymous tipster whose tips are sometimes true, a
  misdirected message containing a login, a headhunter, a nervous employee offering to
  sell access, a blackmail attempt once notoriety is high.
- **Side-mysteries**: multi-stage chains with saved progress. Each stage is found
  through a clue in a news story or an email and advanced by something the player does
  (visit a server, read a file, own a share at the right time). The first set: *the
  Phantom Trader* (someone trades ahead of every crash), *Dead Man's Portfolio* (an
  account still trading for a dead man), *Numbers Station* (a server broadcasting digits
  that predict sector moves).

As built (`reimagined/events/worldevents.cpp`): ten world events, six encounters
(tipster, misdirected login, headhunter, insider, blackmail, admirer) and the three
mysteries above. One daily notification (`RI_NOTIFY_B4_DAILYEVENTS`) rolls for them; at
most one world event and one encounter per day. Progress is saved in the `B4.events`
block. `RiWorldEventsForce (id)` fires an event for tests, and the features smoke test
runs every event, every encounter and the Phantom Trader chain end to end.

All text goes through `UT()`; generated stories and emails keep the language they were
created in (same as vanilla saves).

## 6. Scheduler

- New notification types are dispatched through a registry
  (`reimagined/core/notifyregistry.h`, the follow-up F0-3 left open):
  `RI_REGISTER_NOTIFICATION ( type, "name", runFn, recurMinutes )`. Unknown types in a
  save are dropped with a warning instead of aborting.
- Recurring types (market tick every 60 game minutes, daily event roll) are re-armed
  automatically after a new game or a load, so old saves pick the feature up.
- Fast-forward is safe: missed ticks are processed one per frame until caught up, with
  a cap after very long skips.

## 7. Save data

Extension chunk blocks, nothing inserted into vanilla `Save()/Load()`:

| Tag | Content |
|---|---|
| `B5.market` | whole market state: companies, histories, pending reports, RNG, plus notoriety and per-company standing/heat |
| `B4.events` | event cooldowns, encounter flags, mystery stages |

Old saves load with defaults: the market is seeded from the world's existing companies
and vanilla share history the first time it ticks. `Company::sharehistory` keeps being
filled (monthly) so the vanilla graph and a save opened without this feature stay sane.

## 8. World-state API (for C1, Script Daemon, others)

`reimagined/world/worldstate.h`:

```cpp
int   RiWorldNotoriety ();                         // 0..100
void  RiWorldAddNotoriety ( int amount, const char *reason );
int   RiWorldCompanyStanding ( const char *company );      // -100..100
int   RiWorldCompanyHeat     ( const char *company );      // 0..100
void  RiWorldGrudges ( std::vector<std::string> &out, int max ); // most likely to retaliate
void  RiWorldAdjustStanding ( const char *company, int delta );
void  RiWorldAdjustHeat     ( const char *company, int delta );
bool  RiWorldCompanyIsDefunct ( const char *company );
bool  RiWorldCompanyIsTrading ( const char *company );
int   RiWorldMarketMood ();                        // -100 (panic) .. 100 (euphoria)
void  RiWorldSubscribe ( RiWorldEventFn fn );      // hack reported, crash, bankruptcy, ...
```

### Market monitor

`reimagined/market/market_monitor.*` is a local screen (toolbar button "Stock",
`SCREEN_RI_MARKET`). Overview: index, mood, notoriety, a 60-day index graph and the
day's gainers and losers. List: every company with price and day change. Detail (click
a company): price graph, 30-day change, sector, behaviour, analyst rating, takeover bid,
your standing and their suspicion, then the contract outlook (how often it hires you,
what it pays against the standard rate, the work it wants most) and its rivals. It
refreshes once a game hour.

### Pacing report

`tools/ci/smoke-linux.sh build/linux/bin build/smoke pacing` runs the market and the daily
world events on a fresh game world for three game months with no player, and writes
`build/smoke/pacing/pacing.log`: per month the news stories by kind (and the busiest
day), market events by kind, mails to the player, companies suspended, rescued and
liquidated, the lifestyle mix and the index. `RI_PACING_MONTHS=12` runs longer;
`RI_PACING_HACKS=10` adds an unseen hacker destroying that many systems a month. The run
fails only on wide sanity limits (a dead market, a news flood, mass liquidation in a
quiet world). Code: `reimagined/market/market_pacing.*`. A quiet world gives about 1.3
stories a day and no failures in three months; ten destroyed systems a month gives about
2.2 a day, with roughly two suspensions a month and under one liquidation.

### Tuning

`data/market/*.json` (mods may add their own; later files win):

| key | default | meaning |
|---|---|---|
| `lifestyle_min_days` | 60 | Days a company keeps a behaviour before it may drift to another by itself. Bad news (scandal, breach, distress) still acts at once. 60 gives about one change per company every two and a half months (measured over twelve months with the pacing report); the first version used 14 and changed about monthly. |

## 9. Files touched outside `reimagined/`

Small, marked `ReImagined:` edits only: `world/company/company.cpp` (live price and
history), `world/scheduler/notificationevent.cpp` (registry dispatch),
`world/scheduler/eventscheduler.cpp` (re-arm recurring events),
`world/generator/consequencegenerator.cpp` and `newsgenerator.cpp` (event hooks),
`interface/remoteinterface/shareslistscreen_interface.cpp` (suspended/delisted label).

## 10. Delivery

1. PR 1: this document, notification registry, market simulation + tests, game glue,
   live prices, save block.
2. PR 2: reactive hooks, follow-up news, administration/liquidation, standing, heat,
   notoriety, world-state API, contract hooks and market-driven contracts.
3. PR 3: B4 events, encounters, mysteries.
4. PR 4: market monitor screen (index, movers, per-company detail, contract outlook).
