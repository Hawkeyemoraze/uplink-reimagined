# Missions: registry (D2-c) and twists (B6)

Code: `uplink/src/reimagined/missions/`. Data: `uplink/content/data/missions/*.json`
(format in `MODDING.md`, "Missions (D2-c)"). Unit tests: `tests/reimagined/test_missions.cpp`
(`ri_b6_tests`). In-game test: smoke mode `missions`.

## What the player sees

| Twist | How it looks | Rules |
|---|---|---|
| **Timed** | `URGENT: ...` on the BBS, with a TIME LIMIT line. Pays more (base data: x1.4). | The clock starts when the contract is accepted; the deadline is the mission's due date. When it passes, the usual "Mission FAILED" mail arrives, the score drops as for any failure, and the contract is removed. |
| **Multi-stage** | `Part 1 of 2: ...` on the BBS, with the number of parts and the bonus. | Each part pays as normal. Completing a part brings the next one by mail from the employer, straight into the mission list (not the BBS), against the **same target**. The last part pays the bonus. A missed deadline, or the target disappearing, ends the series (a mail says so). |
| **Investigation** | "Investigate a break-in and trace the intruder", with a time limit. | An NPC agent really broke into one of the employer's internal machines through 3 to 6 systems. Every hop left access logs; some were wiped (recoverable with a log undeleter). Follow the logs back to the attacker's own computer and mail the employer the name. Difficulty and pay follow the length of the trail. |

Base chains: `takedown` (steal a file, then wipe the machine; rating 3+) and `dismantle`
(copy a mainframe, wipe it, destroy it; 72 h per part; rating 6+).

Profiles created before B6 keep the vanilla mix: no twists, chains or investigations.
The decision is stored in the `B6.missions` extension block; a save without that block
counts as B6 only if the profile was created by a SAV63 build.

## World-state conditions and reactions (living economy)

Which jobs appear, and how often, follows the employer's state in the living economy
(`WORLDECON.md`) and the market. Each data row can carry:

- `"when"`: employers allowed to use it (all given keys must hold, lists mean "any of").
- `"react"` (missions and chains): `[ { "when": {...}, "weight": 2.0 } ]`, the weight is multiplied for each reaction that matches.

Keys of `when`: `stress` (`flush`, `tight`, `crunch`), `life` (`stable`, `expanding`, `defensive`,
`ruthless`, `distressed`, `investigated`), `sector` (`boom`, `slump`, `steady`: the mood of the employer's
sector, as in the sector news), `state` (`breach`, `scandal`, `takeover`: the market's current news about the
company), `budget_min` / `budget_max` (weekly contract budget left, credits), `runway_min` / `runway_max`
(months of cash).

Eight candidate employers are drawn per contract; the weights decide both the employer and the job. So a ruthless
company posts more sabotage, a company that was just breached posts investigations (x4 in the base data) and
urgent jobs, a company in a crunch posts fewer expensive jobs, and a flush company in a booming sector pays a
bonus. Budgets and pay factors from the economy still apply on top (hiring weight, pay factor, escrow).

### Twists compose

Every twist rolls on its own. Twists in the same `group` (default: the kind) exclude each other, others stack:
an `URGENT:` contract can also be `BONUS:`. Kinds: `timed` (time limit from acceptance, `hours`, `payment_scale`)
and `premium` (`payment_scale`, no clock). `when` limits a twist to employers in a state, e.g. `timed_crisis`.

## Contracts on the board follow their employer

Once per game hour (and on `mission react`) every contract still on the Uplink BBS is checked against its employer.
A contract is revised **once**; the description then starts with `REVISED:` or `RAISED:` and a notice line is added.

| Employer's state | What happens to a waiting contract |
|---|---|
| cash crunch | fee cut by 15%, `REVISED:` ("short of cash") |
| crunch with under 0.75 months of cash | the contract is withdrawn |
| breach or takeover fight | fee up 20%, `RAISED:`, and a 24 hour limit from acceptance if it had none |
| flush company in a booming sector | fee up 10%, `RAISED:` |

Contracts the player has accepted keep their terms, as do chain stages (the series bonus depends on them). Only contracts the
registry posted are tracked, so story and vanilla one-offs are left alone. `mission board` marks changed contracts with
`revised=1` and ends with `log|employer|id|what|old->new|why` lines (the last 40 changes, not saved).

## Bot control and playtests

`mission templates | twists | view <company> | gen <id|chain:id> [company] | roll <n> | board | accept <n> | done <n> [text] | tracked`
(see `BOT.md`). `mission view` lists every template with its effective weight for that company, `mission roll`
runs the real picker and counts urgent, bonus and chain contracts. Together with `econ` and `stock` a scripted run
can push a company into a crunch and watch what it stops posting.

Automated tests: unit tests `ri_b6_tests` (conditions, parsing); smoke mode `missiontemplates`
(`tools/ci/smoke-linux.sh build/linux/bin build/smoke missiontemplates`, `tools\playtest.bat -Modes missiontemplates`
on Windows; also in the `standard` and `full` suites);
smoke mode `missionsweep` (below); `tools\bot\scenarios\missions.ps1 -Dir C:\temp\bot` drives
a running, logged-in game with the bot only.

## Mission sweep: can every contract be finished?

Smoke mode `missionsweep` (`tools/ci/smoke-linux.sh build/linux/bin build/smoke missionsweep`; `RI_SWEEP_REPEAT=<n>`
contracts per kind, default 3; `tools/ci/seed-sweep.sh --random --count 20 missionsweep` for many worlds). For every kind
the game posts (vanilla steal / destroy single and all, change record academic / social / criminal / generic, find
financial, change account, remove computer, remove user, frame user, investigation, the five B8 DNS kinds) and both
chains it generates contracts, accepts them, checks the employer refuses the mail before the work, does the work in the
world the way the screens do (copy / delete the file, change the record, transfer the money, shut the machine down,
convict the person, edit the DNS record), mails the employer and requires the mission check to accept it and the
payment to arrive. Chains must hand over every later stage. The table `missionsweep.txt` lists, per contract, what
protects the target and the file size. It does **not** play the cracking tools, game time or the trace: that is the
bot's real play (`BOT.md`, steal and destroy of one file behind a plain login), `tools\bot\extra\missionplay.ps1` on Windows.
`traceuser` contracts are never posted on the board (they come from consequences), so the investigation kind stands in.
Found by it: a chain's second stage was silently lost when the target had an industry theme (the fingerprint was taken
before the flavour text rewrote the description); a steal-all dump server reused for the employer's next contract could be
too small for the new files.

## Lifetime counters

`b6.timed_completed`, `b6.timed_failed`, `b6.investigations_completed`, `b6.chains_completed`.

## Adding a mission kind (B8 DNS and later)

1. Write the generator. It gets the employer, an optional shared target (chain stages),
   the data row's `params`, and the stage. It posts the mission with
   `CompanyUplink::CreateMission` and returns it, or NULL to skip.
2. A new kind of objective needs its own mission TYPE from your slot,
   `RI_MISSIONTYPE_FIRST(RI_SLOT_B8) + n` (10 per slot), and a completion check.
   `MissionGenerator::IsMissionComplete` hands unknown TYPEs to the registry, and
   `MissionCompleted` uses the kind's `neuromancer` value. Kinds that reuse a vanilla TYPE
   (e.g. a new way to set up a steal-file job) leave `complete` NULL.
3. Register it in your own .cpp and add a data row:

```cpp
static Mission *GenResolveHost ( const RiMissionGenContext &c ) { ... }
static bool     DoneResolveHost ( Mission *m, Person *p, Message *msg ) { ... }
#define MISSION_RI_RESOLVEHOST ( RI_MISSIONTYPE_FIRST ( RI_SLOT_B8 ) + 0 )
static const RiMissionKind kResolve = { "dns_resolve", MISSION_RI_RESOLVEHOST, GenResolveHost, DoneResolveHost,
                                        0 /*targetMask*/, 0 /*flags*/, 0 /*neuromancer*/, false /*vanilla*/ };
RI_REGISTER_MISSION_KIND ( kResolve );
```

```json
{ "missions": [ { "id": "dns_resolve", "kind": "dns_resolve", "weight": [ 0, 0, 5, 8 ] } ] }
```

Set `targetMask` (COMPUTER_TYPE_* bits) if the kind can work on a target handed to it, so
chains can use it. `vanilla` should stay false for new content (new-profiles-only rule).
Remember that `Agent::AttemptMission` ignores TYPEs it doesn't know, so NPC agents never
take your contracts unless you add that.

## Hooks for other features

`missionhooks.h`: weight and payment hooks (the stock market, B4/B5) and observers
(POSTED, ACCEPTED, COMPLETED, FAILED, STAGE_ISSUED, CHAIN_COMPLETED, CHAIN_FAILED). With
weight hooks registered, 8 candidate employers are drawn per contract and each data row
is weighted per employer, so a hook can steer *which companies* post *which contracts*.
Without hooks the choice is the vanilla one (one random employer).

`RiMissionGenerateEntry ( id, employer )` makes a contract from a data row on demand
(events, story, cheats). `RiMissionStartChain` starts a chain directly.

## Notes for maintainers

- Vanilla `Agent::CheckMissionDueDates` is never called by the game, so due dates did
  nothing before B6. B6 checks only its own contracts (from `Player::Update`).
- Contracts are tracked by pointer, trusted only while the mission is in the player's
  list or on the BBS with the same description and employer. Saved by list + index +
  that fingerprint.
- The next chain stage is issued on the update after completion, outside the mail loop
  in `Person::Update`.
- The staged intrusion does not start a trace, so its logs are "not suspicious" and the
  vanilla admin check doesn't post a second trace contract for it.
