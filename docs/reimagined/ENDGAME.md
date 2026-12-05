# Endgame goals and New Game+ variants (E5)

Code: `uplink/src/reimagined/endgame/` (rules: `endgamerules.*`, engine-free, unit tested in `ri_endgame_tests`).
Data: `uplink/content/data/endgame/base.json`. Achievements: `data/achievements/e5.json`. Manual: `data/manual/endgame.json`.
Smoke modes: `endgame` (Burned) and `endgame_nameless`.

Reasons to stay with an agent after the plot, or at high difficulty: a leaderboard to climb, titles,
a deliberate retirement with a small legacy, two New Game+ rulesets, and a one-time difficulty raise.

## Leaderboard

The player is ranked by **Uplink score** (`Rating::uplinkscore`) among data-defined agent personas.
The spec said "Neuromancer rating", but in Uplink that number is moral alignment and goes negative for
ordinary hacking, so a ladder on it would reward picking mission types, not skill. The Uplink score is
the game's own skill rating, and the thing the BBS and the regulator already key off.

A persona's score on game day `d` (days since 24 March 2010, on the market's 30-day calendar) is

    score(d) = start + per_day * d ^ exponent          exponent 0.9 (per persona override allowed)

Personas are only `id`, `handle`, `start`, `per_day`, `notable`; they are not world `Agent` objects.
The player wins ties. The leaderboard is computed, never saved, so a data change applies at once.

**Pacing check** (`ri_endgame_tests`): a competent-player model gains
`missions_per_day * ( gain_base + gain_per_grade * grade )` Uplink score a day (3 x (1 + 0.5 x grade)).
With the shipped data that model reaches #1 on game day **120** at Rating gains 1.0 and day **164** at 0.75;
the test requires 90 to 400 days (and under 730 at 0.75), that every persona keeps rising, that the curve is
concave, and that the leader's daily gain is always below an Elite-grade (rating 300) player's, so the gap
closes rather than becoming a treadmill. The insider trading pacing run (`pacing`) does not track rating,
so the curve is checked against this explicit model instead.

**Standing** (toolbar button) shows rank of N, the leader and the gap, the current and next title, the top
11 (or the top 7 and the player's neighbourhood), and whether the raise is available.

The Script Daemon remarks once per agent when the player passes a `notable` persona, and on reaching #1.

## Titles

| Title | Uplink score |
|---|---|
| Runner | 60 |
| Ghost | 125 |
| Operator | 300 |
| Phantom | 600 |
| Legend | 1500 |

Each title sends one mail ("You are now known as ...") and bumps `e5.title_<id>` (one achievement each).
Titles gate nothing. An old save with no `E5.endgame` block is caught up silently on its first check; a
Nameless agent's kept rating does not re-announce titles.

## Retirement and the Hall of Agents

**Retire this agent** on Agent Status asks twice ("cannot be undone", then "last chance" naming the legacy
rule). It then:

1. archives the agent in the profile file `endgame.txt` (handle, cause, Uplink score, balance, systems hacked,
   people hurt, high-security hacks, game days, difficulty, New Game+ level and variant, date);
2. earns a **legacy** if the score is at least `legacy.min_score` (220, Professional);
3. logs off as the toolbar exit does, then moves the save off the roster with the original `App::RetireGame`
   (copied to `usersold/`, never erased) and returns to the login screen.

A **Hardcore** death (not a normal-mode death, which lives on in the last autosave) is archived as "fell" and
earns nothing. That is the difference between dying and retiring.

The login screen has **Hall of Agents** (newest first, paged) to the left of Saves. When a legacy is on record a
**Legacy:** button cycles keep for later / Nest egg / Old toolkit / An old friend. The legacy is used up
when a new agent registers with a choice; "keep for later" keeps it.

| Legacy | Gives | Limit |
|---|---|---|
| Nest egg | 1,500c | `max_money` 3,000 (about an hour of early income); data above it is rejected |
| Old toolkit | Log Deleter v1 | the test allows at most one v1 tool |
| An old friend | link to the Night Owl Exchange | one link |

## New Game+ variants

With New Game+ on, an **NG+ rules:** button cycles Standard and the data variants. Variants are layered over
whatever difficulty was chosen (Custom too): `knobs` multiply multiplier knobs and add to addend knobs
(`security_level`), then clamp. The overlay is re-applied when the agent lowers or raises difficulty.

| Variant | Knobs | At registration |
|---|---|---|
| Burned | `fine` x1.25, `b5_regulator` x1.3 | feds heat raised to 40, notoriety +20, flag `e5.burned` |
| Nameless | none | balance set to 0, New Game+ perks not applied, Uplink score = the last archived / ending agent's (else best lifetime), flag `e5.nameless` |

The opening-day chain is unchanged and stays opt-in under both; the smoke modes run it end to end under each.
Nameless keeps the background's one tool (a deliberate choice at registration) and the legacy's tool or link,
but not legacy money. A Nameless agent's high rating means the BBS shows rating-appropriate contracts from day
one; the opening contracts pay before the bank-transfer step, so the chain still completes from 0c.

`ri_endgame_tests` checks that every variant knob exists, that each variant over every shipped preset stays in
every knob's limits, and that the Agent preset itself is still exactly vanilla (the `ri_c6_tests` invariant).

## Difficulty raise

Allowed **once per agent** at rank <= `raise.top` (10) or Uplink score >= `raise.min_score` (300), when a harder
preset exists. The Level panel shows **Raise to X** with a "cannot be undone" confirmation. A preset raises to
the next higher rank; Custom raises to the easiest preset at least as hard in every knob (none if Custom is
harder than Elite anywhere). Raising keeps the `lowered` flag, so "never lowered" achievements stay honest.
Stats `c6.raised` and `e5.raised`.

## Saves and profile

* Agent: block **`E5.endgame` v1** (golden fixture `tests/reimagined/fixtures/saveblocks/E5.endgame.v1.rixc`): flags (initialised, applied, raised), last title announced, best rank,
  variant, legacy used, notable personas passed. A save without it is an ordinary agent.
* Profile: `endgame.txt` next to `lifetime_stats.txt`, written through `platform/atomicfile.h` (`legacy_from`, `last_score`, `last_handle`, one
  tab-separated `hall` line per agent). The Hall of Agents is never in a save.
* `C6.difficulty` is unchanged; the variant is re-derived from `E5.endgame`.

## Hooks

| Where | Call |
|---|---|
| `RiDiffOnNewGame` | `RiEndgameOnNewGame` (latch variant and legacy), `RiEndgameOverlayTable` |
| `RiDiffLower`, `RiDiffRaiseTo` | `RiEndgameOverlayTable` |
| `RiNgApplyPerks` (script 33) | `RiEndgameOnRegistered`; perks skipped by `RiEndgameSkipPerks` |
| `RiNgEndingReached` | `RiEndgameOnEnding` |
| `RiNoteDeath` (A3) | `RiEndgameOnDeath` |
| `LoginInterface::Create/Remove` | `RiEndgameMenuCreate/Remove` |
| `StatusInterface::Create/Remove` | `RiEndgameStatusCreate/Remove` |
| New Game+ panel | `RiEndgameVariantPanelRefresh` |

Conditions: `{ "ngplus_variant": "burned" }`, `{ "endgame_rank": { "max": 10 } }`.

## Verification

```bash
cmake --build build/tests-reimagined --target ri_endgame_tests ri_c6_tests && ctest --test-dir build/tests-reimagined -R 'ri_(endgame|c6)_tests'
tools/ci/smoke-linux.sh build/linux/bin build/smoke endgame endgame_nameless ngplus difficulty opening
```
