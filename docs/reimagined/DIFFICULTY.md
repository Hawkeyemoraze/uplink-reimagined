# Difficulty (C6-a)

Code: `uplink/src/reimagined/difficulty/`. Data: `uplink/content/data/difficulty/base.json`.
Unit tests: `tests/reimagined/test_difficulty.cpp` (`ri_c6_tests`). Smoke mode: `difficulty`.

## What the player sees

* **Login screen, new agents:** a **Difficulty** button under the Hardcore and New Game+ buttons cycles
  Story, Agent, Veteran, Elite, Custom (Custom opens a knob list with - and + per knob, 0.05 steps;
  **Reset to Agent**, **Done**). The choice is remembered in option `game_difficulty`; the Custom values in
  `difficulty_custom.txt` next to the profile. Default: **Agent**, which is exactly the original game.
* **In game:** the toolbar button **Level** shows the agent's difficulty and offers **Lower to X**
  (one step, with a confirmation). Difficulty can be lowered at any time, and raised **once per agent** after reaching
  the top 10 of the leaderboard or Uplink rating 300 (**Raise to X**, "cannot be undone"; see `ENDGAME.md`).
* Hardcore and difficulty are independent.

## What it changes

Every knob is read through `RiDiff ( "knob" )` (multiplier, 1.0 = vanilla), `RiDiffI ( "knob", n )`
(an integer scaled, rounded) or `RiDiffAdd ( "knob" )` (an addend, 0 = vanilla). On Agent every
multiplier is exactly 1.0 and the hooks leave numbers alone (`x * 1.0f` on an integer below 2^24 is exact,
and the unit test walks 14,000 values to prove it).

| Knob | Wired to | Notes |
|---|---|---|
| `trace_speed`, `trace_min_seconds` | `Player::TimeToTrace` | divides the time between hops; the floor is `2 * trace_min_seconds` (Story 4 s, Elite 1 s) |
| `payment` | BBS contract pay | through the contract market's payment hook (`RiAddMissionOfferHook`), so the text of the contract matches. Also covers D2-c chains and twists. Story missions keep their own pay |
| `crack_time` | Password Breaker (both rolls), Decrypter | multiplies the ticks required |
| `fine` | fines from `ConsequenceGenerator` | the fine size, and with it the jail time if it is not paid |
| `security_level` | new worlds | added to every security system of the same corporate systems New Game+ touches, kept between 1 and 5 |
| `npc_agent_skill` | `AttemptMissionEvent::Run` | below 1.0 a rival agent's attempt fails that often and the contract is dropped. Rivals never fail in the original, so values above 1.0 change nothing. No random number is drawn at 1.0 |
| `c1_aggression`, `c1_warning`, `c1_cooldown` | C1 (already read there) | |
| `c1_damage` | read | flood hours, and at most that many files an intruder takes (of 3) |
| `c5_budget`, `c5_window` | read | maze move budget and breach window, never below what the puzzle needs to be solvable |
| `b5_consequence` | read | severity of market shocks from your hacks (capped at 1.0) |
| `scrub_effect` | read (`COVERUP.md`) | how much of a heat tier's floor clock a scrubbed case file removes (never more than nine tenths) |
| `frame_discovery` | read (`COVERUP.md`) | the daily chance that a framed agent finds out |
| `rating_gain` | read | the player's Uplink rating score gains |
| `c3_*` | read | Social Engineer suspicion decay and Route Tap discovery |

New Game+ now also scales ordinary contracts (`payment x (1 + 0.1 N)`) and the C1 threat chance
(`x (1 + 0.25 N)`), through the same hooks, as the B3 spec asked.

## Saves

Block `"C6.difficulty"` v1: preset id, `lowered` flag, and the full knob table in thousandths, written
at the agent's first save. A later data change never alters an existing agent. A save without the block
plays as Agent (`RiDiffReset`).

## Data

`base.json` (merge rules as for D2-a: later layers replace by id):

* `knobs`: `{ "id": { "min", "max", "default", "step", "harder": "up"|"down", "label", "key" } }`.
  `harder` says which direction is harder, so Custom can be ranked and lowered.
* `presets`: `{ "id", "label", "rank", "values": { knob: number } }`. `rank` orders lowering and feeds
  the `difficulty` condition (story 0, agent 1, veteran 2, elite 3). `"remove": true` drops a mod preset;
  `agent` cannot be removed and `custom` is reserved.

A mod can add knobs for its own features and presets with a higher rank.

## Conditions and achievements

* `{ "difficulty": { "min": "veteran" } }` (F-COND). Custom ranks as the hardest preset it is at least
  as hard as.
* `{ "difficulty_lowered": true }`.
* Stats: `c6.agents_<preset>`, `c6.lowered`, `c6.ending_agent_or_harder`, `c6.ending_elite`.
  Achievements (`data/achievements/c6.json`): **By the book** (any ending on Agent or harder) and
  **Elite** (any ending on Elite, never lowered).

## New Game+ variants (E5)

Variants (`data/endgame/`, `ENDGAME.md`) are knob overlays on top of the chosen preset, Custom included:
multiplier knobs are multiplied, addend knobs added, then clamped. Burned: `fine` x1.25, `b5_regulator` x1.3.
The overlay is re-applied after lowering or raising. The Agent preset itself never changes.

## Lowering rules

A preset lowers to the next lower rank. Custom lowers to the hardest preset that is no harder than the
table in every knob (and not the same difficulty). `RiDiffNoHarder` compares knob by knob using `harder`.

## Raising (E5)

Once per agent (`E5.endgame` remembers it), when allowed by `RiEgRaiseAllowed`. A preset raises to the next
higher rank; Custom to the easiest preset at least as hard in every knob and not the same table. Raising keeps
the `lowered` flag. Stat `c6.raised`.
