# C7: Ransomware, botnet and supply-chain implant

> **TL;DR** Design spec for C7: ransomware, botnet and supply-chain implant tools, balanced against the economy; feeds C8's dirty-money ledger. Slot `RI_SLOT_C7` (29), code in `reimagined/c7/`. Game mechanics only, no real-world techniques.

Contents: [1. Economy anchors](#1-economy-anchors) · [2. Ransomware (Ransomware V1 to V3)](#2-ransomware-ransomware-v1-to-v3) · [3. Botnet (Botnet_Controller V1 to V3)](#3-botnet-botnet_controller-v1-to-v3) · [4. Supply-chain implant (Update_Implant V1, V2)](#4-supply-chain-implant-update_implant-v1-v2) · [5. Prices (shop, data/software/c7.json)](#5-prices-shop-datasoftwarec7json) · [6. Tunables (data/c7/base.json)](#6-tunables-datac7basejson) · [7. Saves, events, ids](#7-saves-events-ids) · [8. Counters and achievements](#8-counters-and-achievements) · [9. Using the tools (as built)](#9-using-the-tools-as-built) · [10. Build order](#10-build-order) · [11. Pacing results (ri_c7_tests, Agent difficulty)](#11-pacing-results-ri_c7_tests-agent-difficulty)

Owner request (2026-12-05): add these three tools, balanced against the existing economy, with the
market set up correctly. Sibling feature **C8** (credential stuffing, tumbler, zero-day market) owns the
BBS pricing and the **dirty money ledger** that C7 feeds. Everything here is game mechanics inside
Uplink's fiction: timers, credits, heat and odds. No tool models a real-world technique.

Slot: `RI_SLOT_C7 = 29` (C8 is 30). Code: `uplink/src/reimagined/c7/` (pure rules `c7rules.*`,
engine side `*game.cpp`), tools in `uplink/src/reimagined/taskmanager/`. Data:
`data/software/c7.json`, `data/c7/base.json`. Save blocks `C7.ransom`, `C7.botnet`, `C7.supply`.
Strings `reimagined.c7.*`. Achievements `data/achievements/c7.json`. Tests `ri_c7_tests`.

## 1. Economy anchors

What the numbers below are balanced against (measured in the current tree):

| Anchor | Value |
|---|---|
| Ordinary BBS contract | about 2,000 early to 22,000 late (vanilla base 800 to 2,200 x difficulty, then B5 market pricing) |
| Mid/late tools | Route Tap 8k/16k/30k, Social Engineer 5k/12k/25k, Monitor Bypass up to 25k, LAN Spoof 45k, HUD LAN View 50k |
| Heat | break-in noticed corp +8, traced corp +15 feds +5; feds start backtracing at 60, raid at 90; decay 2/day |
| Fines | Route Tap traced: tier x 1,000 |

Design rule. Normal speed runs one game second per real second and players fast-forward through
waits, so income per game day says little. The yardstick is **credits per break-in**: every use of
these tools costs about the effort of one contract (find the system, get admin, clean the logs).
Against a contract's mid pay at the stage the tool is bought (3,000 early, 7,000 mid, 14,000 late),
Ransomware should earn 0.9x to 2x per case in expectation, botnet rent 0.1x to 0.5x per node over the
node's life, and an implant's sale 0.4x to 1.5x per plant, with the logins on top. Every tool must
also bring heat that, left alone, pushes the player toward the C1 threat curve. High payout,
high heat, as the owner asked. All payouts go through the C6 `payment` knob and the New Game+
contract scaling (`x (1 + 0.1 N)`), and every one is reported to C8 with
`RiDirtyIncome ( credits, source )` after the money lands. C7 adds no feds heat for income itself;
the ledger does that.

## 2. Ransomware (`Ransomware` V1 to V3)

**Use.** Connected to a company computer (internal services, mainframe, file server) with admin
access, run the tool and confirm. It "locks" the machine for the story: its file screen shows
LOCKED, contracts that need its files fail until it is restored, and a ransom note is mailed to the
company. A **ransom case** opens.

**The race.** Every game hour the case advances:

* The company's **restore progress** rises by `restore_rate (3 %) x (1 + 0.15 x security level) x size_mod / tier_resist (1.0/1.4/1.8)`.
  Banks and large companies restore faster (`size` factor). When it reaches 100 the company restored
  from backups and pays nothing.
* The company **pays** with chance per hour `pay_base (20 per mille) x (1 + hours / 12) x (1 - progress / 100)`,
  so pressure grows with hours locked and falls as the restore nears the end; Distressed and Defensive companies pay more often,
  Expanding ones less. Banks and Government never pay.
* After `deadline_hours` (48) the case closes as refused.

**Payout.** `demand = clamp ( demand_base x size_factor x tier_mult, demand_min, demand_max )`,
then the C8 valuation factor (`RiUndergroundValuationFactor`: square root of the share price over the
market median, 0.6x to 2.0x, the same factor that prices stolen user databases), the C6 `payment` knob and NG+. `size_factor = clamp ( size / 20, 0.5, 2.0 )`. Defaults: base 12,000; tier x1.0/1.3/1.6; clamp 3,000 to
45,000. Simulated (20,000 cases per tier, security 1 to 5, sizes 5 to 40,
`ri_c7_tests`): V1 pays 30 % of cases, V2 44 %, V3 74 %, after 7 to 20 game hours. See section 11.
One active case at V1, 2 at V2, 3 at V3.

**Consequences.**

| Event | Effect |
|---|---|
| Lock (always noticed) | corp heat +20, market `RI_SHOCK_SYSTEM_SHUTDOWN` severity 0.4, company turns Defensive |
| Paid | money to the account, `RiDirtyIncome ( demand, "ransom" )`, news "X pays hackers" a few hours later |
| Restored or refused | news "X restores systems after attack", extra corp heat +5 |
| Install log still on the machine when the case closes | traced: fine `fine_per_tier x tier`, corp +15, feds +5 (same as being traced today) |
| Same company again within `cooldown_days` (30) | refused by the tool: "target hardened" |

V3 also locks the company's backups: restore rate x0.7 (already in the rates above).

## 3. Botnet (`Botnet_Controller` V1 to V3)

**Recruit.** Connected with admin access to any computer that is not a bank, Government or story
machine, run the tool and press Recruit: the machine becomes a node. Max nodes 10/25/50. Each
recruit leaves a suspicious "remote agent installed" log.

**Daily sweep.** Each node may be discovered: `node_discovery` 4/3/2 % per day, x1.5 while renting,
+1 % per 10 days of age, x the C7 knob `c7_discovery`. A discovered node is removed; if its install log
is still there, corp heat +6 for its owner.

**Rent out.** A toggle in the tool. While on, the botnet earns `rent_per_node` (45 credits) x nodes x
tier factor (1.0/1.15/1.3) per game day, paid daily by mail from a broker, through
`RiDirtyIncome ( credits, "botnet_rent" )`. 25 nodes at V2 earn about 1,300 a day: steady but well
under active contract work, and it raises discovery.

**Flood.** Aim the botnet at a target IP. For `flood_minutes` = 2 per 5 nodes (max 20 game
minutes) the target's trace runs at `flood_trace_mult` (0.5) and its monitors do not report, for any
connection that ends on it. Then the botnet is spent for `flood_cooldown_hours` (8): no renting, no
flood. Every node rolls discovery once more at x2. Target corp heat +10, feds +3, market
`RI_SHOCK_BAD_NEWS` severity 0.2. A flood does not touch bank or Government trace (they reroute).

## 4. Supply-chain implant (`Update_Implant` V1, V2)

**Plant.** Connected with admin access to an internal services machine of a **software vendor**
(a listed company in the market's Technology sector), run the tool. A suspicious "build signed"
log is left. One implant at a time at V1, two at V2.

**Incubation.** The vendor ships its next update after `incubation_days` (10 at V1, 7 at V2). Each
day before that the implant may be found (`implant_discovery` 6/4 %, x `c7_discovery`). If found:
log still there means traced (vendor heat +25, feds +10, fine 5,000 x tier); otherwise "implant
lost" mail and vendor heat +10.

**Payoff.** When the update ships, `customers` companies (5 to 8 at V1, 8 to 12 at V2), chosen from
listed companies other than the vendor, get the backdoor: for each, one of its computers is added
to the player's links with an admin code in `Agent::codes`. A mail lists them. The codes stay valid
until that company changes its codes (C3 Social Engineer alerts, maintenance). The player can also
**sell the list** once, through the tool, for `sale_per_customer` (1,500) x customers, paid through
`RiDirtyIncome ( credits, "supplychain" )`.

**Fallout.** Each day after the update, each backdoor is found with 3 %. When half are found, the
vendor gets news "Update from X was compromised", market `RI_SHOCK_BAD_NEWS` severity 0.7, and
the vendor's heat +15 (no trace to the player unless the log is still on the machine).

## 5. Prices (shop, `data/software/c7.json`)

| Tool | V1 | V2 | V3 | Size |
|---|---|---|---|---|
| Ransomware | 9,000 | 18,000 | 35,000 | 3 |
| Botnet_Controller | 7,000 | 15,000 | 28,000 | 2 |
| Update_Implant | 20,000 | 40,000 | | 4 |

Payback at expected value: Ransomware V1 about 2 to 3 cases, Botnet V1 about 10 days of
rent with 10 nodes, Update_Implant V1 one sold list plus the contracts the codes make easy. Task
Manager limit: one copy each (one-shot utilities).

## 6. Tunables (`data/c7/base.json`)

Every number in sections 2 to 4 lives here, merged by key like other data files. Knobs:
`payment` (C6, all payouts), `c7_discovery` (new, multiplier, harder = up, default 1.0; Story 0.7,
Veteran 1.2, Elite 1.4).

## 7. Saves, events, ids

* `C7.ransom` v1: cases (ip, company, tier, hours, progress, demand, state) and per-company cooldowns.
* `C7.botnet` v1: nodes (ip, age), renting flag, cooldown end hour.
* `C7.supply` v1: implants (vendor, ip, tier, days, shipped, customers, found count, sold flag).
* One recurring notification `RI_NOTIFY_C7_TICK` every 60 game minutes drives all three
  (hourly for ransom cases, daily work on the 24th tick). No new OIDs needed.

## 8. Counters and achievements

Stats: `c7.ransom_paid`, `c7.ransom_restored`, `c7.ransom_credits`, `c7.botnet_recruited`,
`c7.botnet_floods`, `c7.botnet_rent_credits`, `c7.implant_shipped`, `c7.implant_found`.
Achievements: *Pay up* (first ransom paid), *Herder* (50 nodes at once), *Trusted update*
(an implant ships to 10 or more customers).

## 9. Using the tools (as built)

Each tool is one status bar under the top toolbar, below the C1 tools (rows 3 to 5).

* **Ransomware**: connected with admin, the bar says "click to arm against X". Click once to
  arm, again within 6 seconds to lock. Not connected, it shows the open cases and the best
  restore progress. The locked system is shut down (vanilla `isrunning`) until the case closes,
  so it refuses connections like any downed system.
* **Botnet_Controller**: the bar recruits the connected system ("click: recruit"); **Rent**
  toggles renting; **Flood** floods the connected system (no access needed); **x** closes. A
  flood halves the trace speed of the flooded system (`Player::TimeToTrace`, one hook marked
  `ReImagined (C7)`), switches off its enabled monitors and switches them back on when it ends.
* **Update_Implant**: connected with admin to a Technology company's internal services machine,
  click twice to plant. Not connected and with a shipped list, click twice to sell it. A backdoor
  is a real account (security 1) in the customer system's record bank, with the login saved in
  the player's codes; a found backdoor is that account removed. Selling lets buyers in, which
  closes one backdoor at once.

Smoke mode `c7` (`tools/ci/smoke-linux.sh build/linux/bin build/smoke c7`) drives all three through
the real engine in a new world and checks the three save blocks survive save and load.

## 10. Build order

1. This spec, slot 29, `data/c7/base.json`, pure rules + unit tests with the pacing check, the
   `c7_discovery` knob.
2. The three tools, their engine files (`c7game.cpp`, `c7botnet.cpp`, `c7implant.cpp`), shop rows,
   achievements, stats labels and smoke mode `c7`. One PR, because the three share the tick,
   the helpers and the tool bar.
3. Ransom demand scaled by C8's valuation factor; every lock, recruit, flood and plant calls the
   pentest feature's `RiPentestOnPlayerAttack` (compiled in when its header exists).

## 11. Pacing results (`ri_c7_tests`, Agent difficulty)

| Tool | Result | Yardstick |
|---|---|---|
| Ransomware V1 | pays 30 %, average demand 13,700, expected 4,000 per case (1.33x) | contract 3,000 |
| Ransomware V2 | pays 44 %, average demand 17,800, expected 7,550 (1.08x) | 7,000 |
| Ransomware V3 | pays 74 %, average demand 22,000, expected 15,900 (1.14x) | 14,000 |
| Botnet V1 / V2 / V3 | a rented node lasts 17 / 22 / 33 days and earns 750 / 1,160 / 1,930 (0.25x / 0.17x / 0.14x) | 3,000 / 7,000 / 14,000 |
| Update_Implant V1 / V2 | survives incubation 54 % / 75 %, expected sale 5,650 / 11,300 (0.81x), plus 6.5 / 10 customer logins | 7,000 / 14,000 |

The test fails if a change to `data/c7/base.json` moves any of these outside its band, so tuning
stays honest. A paid ransom is 2x to 5x a contract (high payout), at the price of corp heat +20,
the C8 dirty-money feds heat, and a fine if the log is left behind.
