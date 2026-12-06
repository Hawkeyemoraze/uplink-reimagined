# Persistent named rival hackers (Batch 3)

Code: `uplink/src/reimagined/rivals/`. Roster and tuning: `data/rivals/*.json`.
Unit tests: `ri_rivals_tests`. The existing `pacing` smoke includes rivals in its no-player world.

> **Goals.** Rivals now pursue persistent goals (raids, shadowing the player's targets, framing the player) and leave traces: see `RIVALGOALS.md`. The canned market shocks of the daily job model below are replaced by goal raids.

Rivals are profile-world characters, not temporary mission NPCs. Four named hackers progress, compete for ordinary BBS work, cause attributed market events, write to the player and retaliate through C1. Their money, Neuromancer-style score, notoriety, grudges, relationships and counters survive save/load.

## Roster

| Handle | Name | Specialty | Home turf | Skill / aggression / greed / grudge | Personality and neutralize role |
|---|---|---|---|---|---|
| GLASSWREN | Mara Voss | Research/file theft | Technology | 72 / 38 / 68 / 44 | Precise and vain; the one rival who can be exposed in a playthrough |
| BRUTECHOIR | Darius Kade | Destruction | Industrial | 64 / 88 / 52 / 86 | Loud and vindictive; long-term counter-attacker |
| MOTHLEDGER | Selin Rook | Records and financial fraud | Finance | 81 / 56 / 91 / 72 | Patient and debt-driven; long-term economic rival |
| NULLSAINT | Ivo Quill | Tracing and people-hunting | Defence | 88 / 73 / 31 / 64 | Obsessive surveillance specialist; long-term rival |

`home_server` names the high-security private box created by the existing C1 counter-trace system. Text-only personality lines are in the same JSON row; no portrait dependency was added.

## Progression and living-market effects

Every game day, each active rival attempts work on its own deterministic schedule. `npc_agent_skill` scales success:

```
success chance = clamp(45 + skill * 0.45 * npc_agent_skill, 10, 95)%
base pay        = 500 + skill * 24 + lifetime score / 80
job pay         = clamp(base pay * random(0.75, 1.25), 0, 6000)
score gain      = 20 + skill / 3 + random(0, 29)
next job        = 2 to 5 days later
```

Damaging jobs have a specialty-dependent chance to become a `RiMarket::ApplyShock` call. The adapter selects an unprotected, trading company in the rival's sector or explicit turf. Shocks are always `byPlayer=false`; they therefore do not mark the player's option positions as player-caused insider trades. Every third damaging job also creates a named news story. Allies continue simulated careers and market activity but stop competing for the player's contracts.

BBS claims add the lesser of the listed payment and 6,000c to rival income, plus `30 + skill/4` score and 2 notoriety. No payment is created for or removed from the player.

## BBS competition

* Only registry-posted, non-Special, non-fine, non-plot contracts enter the claim pool.
* A relevant specialist may claim a contract after 12–48 game hours. High notoriety and greed shorten the window; pay above 10,000c and an active grudge shorten it further.
* High-notoriety rivals receive the largest weight for lucrative work. Grudges let rivals bid outside their specialty.
* Claims are capped at **20% of eligible posted offers** (hard maximum 24% even for modified tuning). A claim is never considered when four or fewer ordinary contracts remain.
* Claims already chosen but not yet taken count toward the cap (before the balance playtest they did not, and the pacing run measured 33%).
* Acceptance removes the pending claim. A successful claim removes the real BBS mission. A "Contract taken" notice naming the handle is sent only for contracts the player could accept, and at most once every `claim_mail_hours` (72); other claims just leave the board (`BALANCE.md`).
* Pending claim clocks are deliberately not save objects: after an old-save load or a version upgrade, the next tick rebuilds eligibility from the live BBS. Persistent rival state is saved separately.

This preserves available work while making passivity visible. Agent difficulty uses the base rates. C6's `c1_aggression` scales retaliation and `npc_agent_skill` scales rival success; neither is bypassed. Elite therefore makes successful, richer and more dangerous rivals rather than changing the story protections.

## Grudges and counter-play

| Trigger / state | Effect |
|---|---|
| Player accepts a contract in a rival's specialty | +8 grudge to that specialist |
| Player completes an attack against a company in the rival's sector or turf | +12 grudge |
| Grudge 25 | Faster bidding and snooping; each active snooper adds 1% + grudge/5000 trace risk, total capped at 1.12x |
| Grudge 70 and aggression 60+ | Eligible for a named C1 threat after warning signs |
| Counter-attack cooldown | 21 game days; daily start chance `35% * c1_aggression` |
| Grudge decay | One point every `1 + (100-grudge_holding)/20` days |

C1 receives `agent:<full name>`, so the intrusion, counter-trace, gateway, case notes and monitor name the actual roster rival rather than "unknown". Trace risk only changes the existing per-hop trace interval; it does not start traces or bypass C1's warning/fairness rules.

## Contact and narrative presence

Rivals use their data-defined taunt, offer, warning and tip lines in anonymous mail. Ordinary contact is rare, and waits until the player has Uplink rating `contact_min_rating` (3); no rival mail is sent before the game start date (the new-game world run-up); hostile and allied contact has a 45% daily opportunity after a 14-day cooldown. Named market-crash stories and Script Daemon lines cover retaliation and alliances. All generated wrapper text uses `UT()`/`UtFormat`.

## Neutralize flows

1. During a named rival's intrusion or backtrace, run **Counter_Trace V3** as in C1.
2. Connect to the revealed home server (5-second trace), breach it and copy `casenotes_<handle>` to the player gateway.
3. Open **Rivals** on the toolbar:
   * **Offer alliance**: clears grudge and agent heat. The rival stops BBS claims, snooping and attacks, and occasionally sends a target tip. Unlocks `b3rivals.strange_bedfellows`.
   * **Expose** (GLASSWREN only): requires the case notes, uses C1's report/arrest flow, ends the threat, adds 15 federal heat and 2,000 Neuromancer score, and unlocks `b3rivals.unmasked`.

The other three rivals refuse exposure and remain long-term presences. `RiRivalsOnExposed(handle,name,notoriety)` is the engine-neutral integration point for an FCC investigation database; this branch does not depend on that sibling implementation.

## Protected-content rules

* `MISSION_SPECIAL`, fine missions and contracts whose employer is a protected plot company are never claimed.
* Simulated shocks explicitly reject `RiMktCompany::isProtected`, suspended and defunct companies.
* Rival code never calls a Special-mission completion path and never damages story gates.
* Only ordinary BBS entries can disappear, and the four-contract floor is checked again at removal time.
* Rival shocks use the existing world-state/market API and player-taint flag, so no protected-content or trading internals are duplicated.

## Save compatibility

Extension block **`B3.rivals` v1** stores roster ids (not pointers), RNG, simulation day, offer/claim counters, money, score, notoriety, grudge, relationship state, job/contact/attack clocks and pacing counters. Data/tunables stay in JSON.

Old SAV63 saves without the block seed all four rivals on the first tick. Older saves first use the existing SAV63 migration. Unknown/newer blocks follow the extension-chunk skip rules. Vanilla object layouts and scheduler object ids are unchanged; the recurring hourly notification is registered in reserved slot 33.

## Balance and verification

### Deterministic model run

`ri_rivals_tests` runs 360 days with no player and validates the shipped roster, income caps, progression, claim cap, minimum-board floor, grudges, alliance/exposure rules and a binary save round trip.

| Measure | Result |
|---|---:|
| Combined rival income | 776,879c |
| Market shocks emitted | 91 |
| BBS claims | 200 / 1,000 eligible offers (20.0%) |
| Minimum ordinary contracts left | 4 |
| Exposable rivals | 1 / 4 |

The cap proves a default share below 25%; the live adapter separately re-checks the four-job floor. Rival market activity is always marked non-player, so the blind-option-buying player-taint stats in `ri_trading_tests stats` are unchanged by construction; the command remains the regression check for option-return tolerances.

### Engine pacing run

```sh
RI_PACING_MONTHS=12 tools/ci/smoke-linux.sh build/linux/bin build/smoke pacing
```

The pacing log now prints per-rival income, contracts claimed and market shocks in addition to the existing monthly market/news report. Windows uses the same `pacing` mode through the normal Windows smoke workflow. CI should run the complete unit suite and Linux/Windows smoke workflows; local command results are recorded in the PR rather than inferred from the model alone.

### Focused commands

```sh
cmake -S tests/reimagined -B build/tests-reimagined -G Ninja
cmake --build build/tests-reimagined --target ri_rivals_tests ri_trading_tests
ctest --test-dir build/tests-reimagined -R 'ri_rivals_tests|ri_trading_tests' --output-on-failure
build/tests-reimagined/ri_trading_tests stats
RI_PACING_MONTHS=12 tools/ci/smoke-linux.sh build/linux/bin build/smoke pacing
```

## Files outside `reimagined/rivals/`

* `reimagined/core/ids.h`: append-only slot 33 reservation.
* `reimagined/market/market_pacing.cpp`: daily rival progression and report lines.
* `world/player.cpp`: one marked line scales the next trace-hop interval by `RiRivalsTraceRisk()`.
* `reimagined/defense/defense_game.cpp`: one marked guard makes the existing Monitor report button obey the named-roster exposure rule.
* `data/achievements/rivals.json`, `data/manual/rivals.json`, `docs/OWNERSHIP.md`, and the standalone test registration.
