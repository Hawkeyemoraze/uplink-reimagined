# C1: Defensive gameplay

> **TL;DR** Design spec for C1 defensive gameplay: rival backtraces and gateway attacks with a hard rule of two warnings before any strike. Slot `RI_SLOT_C1` (21). For the built result read `../DEFENSE.md`.

Contents: [1. Player experience](#1-player-experience) · [2. Strike types](#2-strike-types) · [3. Defence, repair, counter-hack](#3-defence-repair-counter-hack) · [4. Pacing and fairness rules (unit tested, defenserules.cpp)](#4-pacing-and-fairness-rules-unit-tested-defenserulescpp) · [5. World hooks](#5-world-hooks) · [6. Code plan](#6-code-plan) · [7. Test plan](#7-test-plan)

Rival hackers and the companies you hit can backtrace you and attack your gateway. You get warning
signs first, you can harden the gateway, repair damage and hit back. Frequency scales with heat
(notoriety). Fairness is a hard rule: **no strike without at least two warning signs and a
minimum warning time**.

Slot: `RI_SLOT_C1` (21). Folder: `uplink/src/reimagined/defense/`. Doc on landing:
`docs/reimagined/DEFENSE.md`.

---

## 1. Player experience

1. **Heat builds.** You leave logs, get traced, destroy files, frame an agent. Nothing visible
   happens yet, except that the Gateway Monitor's "Threat" line slowly changes from *quiet* to
   *rumours* to *interest* to *active hostility*.
2. **Recon (warning signs).** An attacker picks you. Over the next 10 to 60 game minutes (preset
   dependent, see C6) you see at least two of:
   * inbound **probe entries** in the new Gateway Monitor log ("Port scan from 312.44.81.9");
   * a **mail** from an informant contact (F-MAIL) or a BBS rumour: "Someone is asking around
     about an agent with your handle";
   * the **Trace Tracker** briefly showing an *inbound* trace (new flashing state, read only);
   * a rise in gateway **proximity** (vanilla `Gateway::proximity`, already shown by the Motion
     Sensor) for physical threats only.
3. **Strike.** One of the strike types below. You can respond while it runs.
4. **Aftermath.** Damage is listed in the Gateway Monitor with a repair button; news may report
   it (B4/B5 news hook); the attacker becomes a known rival with a dossier.
5. **Counter-hack (optional).** If you identified the attacker, their gateway shows up as a
   server you can break into to end the feud for good.

## 2. Strike types

| Strike | Who | What happens | Counter-play during the strike | Damage if it lands |
|---|---|---|---|---|
| **Backtrace** | rival agent, corp security | The attacker walks your last route back node by node. | Each bounce node whose access log of your connection is gone (deleted with Log Deleter, or never written because of admin access) stops the walk. Delete logs, or reroute. | Your gateway IP is known: next strike in this threat skips recon, and corp heat converts to a fine (vanilla Pay Fine mission) |
| **Intrusion** | rival agent | An inbound connection to your gateway with a progress bar (like the vanilla trace bar, but red, in the Gateway Monitor and the HUD). | **Disconnect intruder** button (needs `Gateway_Firewall` hardware tier 1+), or run `Counter_Trace` to find them, or let your Gateway Firewall slow them. | Files stolen or deleted from the gateway databank (one per 25% of progress the firewall did not stop); one random software item is **corrupted** (cannot run until repaired) |
| **Flood** | rival agent, corp | Bandwidth to your gateway drops (modem speed halved) for 2 to 12 game hours. Downloads and crackers slow. | `Traffic_Filter` software running cuts the effect in half; Gateway Firewall tier 3 makes you immune | Time only |
| **Frame** | rival agent | They plant a criminal record entry with your name in the Global Criminal Database. | Visible as a warning mail from an informant ("your name came up at the GCD") giving you time to remove it. | Fed heat +20 and, if still there after 3 game days, the vanilla arrest checks treat you as having a conviction |
| **Bounty** | corp | The company posts an anonymous BBS mission "Trace the hacker responsible for..." naming your handle. NPC agents may take it. | You can see and read it on the BBS (and even accept it yourself, which gets you fined: a joke the game can afford). Clearing heat with that corp (pay it off via a story-style mail, or wait) removes it. | An NPC agent completing it starts a Backtrace with no recon (they already have your route) |
| **Raid** | feds only, at fed heat 90+ | Vanilla physical arrest flow (`ArrestEvent`/`SeizeGatewayEvent`), unchanged except that it now also needs the two warning signs (proximity + informant mail). | Vanilla: Gateway Self Destruct, leave | Vanilla game over or gateway loss |

Strike choice: weighted by attacker kind and the player's gateway (no Flood on a gateway whose
modem is already the slowest; no Intrusion if the databank is empty and no software is
corruptible). Weights in `data/defense/base.json`.

## 3. Defence, repair, counter-hack

### Hardware (`data/hardware/c1defense.json`, type `security`, value = tier)
Gateway security hardware already exists as an upgrade type (`GATEWAYUPGRADETYPE_SECURITY`,
limited by `GatewayDef::maxsecurity`). C1 adds rows; C1 code reads installed tiers by name prefix
through `Gateway::IsHWInstalled` (A7 does the same for the task manager tier).

| Name | Cost | Effect |
|---|---|---|
| `Gateway Firewall (Level 1)` | 6,000 | Enables *Disconnect intruder*; intrusions progress 25% slower |
| `Gateway Firewall (Level 2)` | 14,000 | 50% slower; flood effect -25% |
| `Gateway Firewall (Level 3)` | 30,000 | 75% slower; immune to flood |
| `Intrusion Monitor` | 4,000 | Recon signs arrive earlier (+50% warning time) and the monitor names the attacker *kind* |
| `Backup Array` | 9,000 | Nightly snapshot of the gateway databank; repair restores lost files for free |

### Software (`data/software/c1defense.json`, tools registered with `RI_REGISTER_TOOL`)
| Name | Versions | Does |
|---|---|---|
| `Counter_Trace` | 1 to 3 | During an intrusion or backtrace, traces the attacker back. V1 gets the attacker's *kind*, V2 their last bounce, V3 their gateway IP (the counter-hack target). Takes CPU like a cracker (A7 floors apply). |
| `Traffic_Filter` | 1 to 2 | While running, flood effect halved (V2: three quarters). Background tool, low CPU. |
| `Gateway_Scan` | 1 | Checks the databank and software for corruption and planted files (an attacker can leave a planted "evidence" file that a later Frame uses). |

### Repair
* Corrupted software: **Repair** button in the Gateway Monitor. Free with `Backup Array`, else
  costs 25% of the software's shop price, takes 10 game minutes (a `RiRepairEvent`).
* Stolen or deleted files: restored only from `Backup Array`.
* No hardware is ever destroyed by C1 (only Raid, which is vanilla).

### Counter-hack
With the attacker's gateway IP (Counter_Trace V3, or Route Tap V3 captures of rival traffic,
C3), C1 creates a server lazily from `data/servers/c1_rivalgateway.json` (a D2-b template:
password screen, file server, log screen, "console" screen) named "<alias>'s Gateway", traced fast
(5 s), listed only in your links. Inside:
* deleting their tool files ends the current threat and halves their `agent:` heat;
* copying their **"case notes"** file and mailing it to the company they worked for, or to the
  feds via the IBI Case Files Database (B1), gets them arrested: `Person::SetStatus(INJAIL)`,
  heat to 0, vanilla arrest news, stat `c1.rivals_jailed`;
* their bounty missions and dossiers vanish with them.

## 4. Pacing and fairness rules (unit tested, `defenserules.cpp`)

* No threats in the first **7 game days** of an agent, during the vanilla tutorial, or while a
  Revelation outbreak is active (Act 5, the game already has enough pressure).
* At most **one active threat**; after a strike, a cooldown of 2 game days (preset knob).
* Threat chance per game day = `base_rate x heat_curve(RiHeatTotal()) x RiDiff("c1_aggression")`.
  Default `base_rate` 0.05 and `heat_curve` = 0 below 15, linear to 1.0 at 60, then 1.5 at 100.
  The attacker is the top heat faction (weighted random among the top three).
* Recon lasts `max(warning_min, rand(warning_range))`, default 15 to 60 game minutes,
  `warning_min` scaled by `RiDiff("c1_warning")` (Story preset: 2x longer). The Intrusion Monitor
  adds 50%.
* **Two distinct warning signs** must have been shown (and logged in the Gateway Monitor) before
  the strike event is allowed to fire. If the game cannot show them (for example the player is
  offline the whole time), the strike is postponed, never skipped silently into damage.
* Game time skips (sleeping through a hardware install) never jump past a recon window: the strike
  is rescheduled to fire 2 game minutes after the skip ends.

## 5. World hooks

* **B4/B5** (not started): C1 uses F-HEAT; if B5 lands first, B5 builds F-HEAT and C1 reads it.
  C1 calls `NewsGenerator` only through a small `RiNewsPost(headline, body)` helper so B5 can
  restyle it. B4's event framework, if present, can start a threat (`RiDefenseStartThreat(faction,
  kind)`), for example a company that went bankrupt (B5) hiring a rival out of spite.
* **B4/B5 stock market**: a company whose stock you crashed gets corp heat +30 (hook inside B5).
* **C3**: Route Tap V3 captures can reveal a rival's IP (skip Counter_Trace). Social Engineer is
  useless against rivals (they are people, not companies) by design.
* **Script Daemon**: may "monitor my gateway" and announce warning signs, and run Traffic_Filter
  on command; it never fights back by itself (brief rule: no strategic decisions).
* **A7**: Counter_Trace and Traffic_Filter go through `TaskManager::CheckCanRun`.
* **C6**: knobs `c1_aggression`, `c1_warning`, `c1_cooldown`, `c1_damage`.

## 6. Code plan

| File | What |
|---|---|
| `reimagined/defense/defense_ids.h` | `OID_RI_C1_THREATEVENT` (+0), `OID_RI_C1_REPAIREVENT` (+1), `SCREEN_RI_C1_MONITOR` (local +0) |
| `reimagined/defense/defenserules.{h,cpp}` | Pure: threat chance, attacker choice, strike choice, warning schedule, damage resolution. Unit tested. |
| `reimagined/defense/threats.{h,cpp}` | Threat state machine (`recon -> strike -> aftermath -> done`), rival dossiers, save block |
| `reimagined/defense/threatevent.{h,cpp}` | `RiThreatEvent : UplinkEvent` (one per stage change), registered with `RI_REGISTER_UPLINK_OBJECT`. Daily `RiThreatSweepEvent` reschedules itself (like C3's `OID_RI_TAPSWEEP`). |
| `reimagined/defense/gatewaymonitor_interface.{h,cpp}` | Local screen: threat line, event log (probes, intrusions, repairs), damage list with Repair, intrusion bar and Disconnect button. HUD button `ri_c1_monitor` (`RI_REGISTER_HUD_BUTTON`, visible once any C1 hardware is owned or a threat has happened) |
| `reimagined/defense/hudalert.cpp` | Red flashing HUD indicator during an intrusion (button `ri_c1_alert`), so the player notices even with the monitor closed |
| `reimagined/taskmanager/{countertrace,trafficfilter,gatewayscan}.cpp` | Tools |
| `uplink/content/data/defense/base.json` | Tunables below |
| `uplink/content/data/{hardware,software}/c1defense.json` | Shop rows |
| `uplink/content/data/servers/c1_rivalgateway.json` | Template (not generated at world creation: `"enabled": false`, created by code) |
| `uplink/content/data/achievements/c1.json` | Achievements |

Original-file hooks (one line each, `ReImagined (C1):`):
* `world/generator/consequencegenerator.cpp`: `ComputerHacked`, `CaughtHacking`,
  `MissionCompleted` call `RiHeatAdd`.
* `interface/taskmanager/tracetracker.cpp`: draw inbound-trace state when `RiDefenseInboundTrace()`.
* `world/computer/gateway.cpp` `Gateway::GetBandwidth`: multiply by `RiDefenseBandwidthFactor()`
  (1.0 when no flood).
* `interface/taskmanager/taskmanager.cpp` `RunSoftware` (or A7's `CheckCanRun`): refuse corrupted
  software with a message.
* `world/scheduler/arrestevent.cpp` / `seizegatewayevent.cpp`: postpone if the two-sign rule is
  not met (Raid fairness).

### `data/defense/base.json`
```json
{ "format": 1,
  "pacing":   { "grace_days": 7, "base_rate": 0.05, "cooldown_days": 2,
                "warning_minutes": [15, 60], "heat_curve": [[15,0],[60,1.0],[100,1.5]] },
  "attackers": {
     "agent": { "strikes": { "intrusion": 4, "backtrace": 3, "flood": 2, "frame": 1 } },
     "corp":  { "strikes": { "backtrace": 4, "flood": 2, "bounty": 3 } },
     "feds":  { "strikes": { "raid": 1 }, "min_heat": 90 } },
  "signs": [ "probe_log", "informant_mail", "inbound_trace", "proximity" ],
  "repair": { "price_fraction": 0.25, "minutes": 10 } }
```

### Save block `"C1.defense"` v1
Active threat (attacker key, kind, stage, signs shown bitmask, scheduled times, strike progress),
rival dossiers (alias, gateway IP if known, encounters, jailed), damage list (corrupted software
names, lost file titles), backup snapshot (titles + sizes of databank files at last nightly
backup), last-threat date, counters. `reset` clears all. Events are vanilla-scheduler objects
saved by the core save.

### Strings (`reimagined.c1.*`)
`monitor_title`, `threat_quiet`, `threat_rumours`, `threat_interest`, `threat_hostile`,
`log_probe`, `log_intrusion_start`, `log_intrusion_blocked`, `log_flood`, `log_repair`,
`disconnect_intruder`, `repair`, `repair_cost`, `corrupted`, `intrusion_bar`,
`mail_informant_subject`, `mail_informant_body`, `mail_bounty_subject`, `news_breach_headline`,
`tool_countertrace_*`, `tool_trafficfilter_*`, `tool_gatewayscan_*`, `refuse_corrupted`.

### Stats and achievements
Stats: `c1.threats`, `c1.signs_seen`, `c1.intrusions_blocked`, `c1.strikes_taken`,
`c1.files_lost`, `c1.repairs`, `c1.counter_traces`, `c1.rivals_jailed`.
Achievements: "Nobody home" (block 5 intrusions), "Return to sender" (jail a rival),
"Clean hands" (survive a backtrace because every log was gone).

## 7. Test plan

* **Unit (`ri_c1_tests`)**: heat curve and chance; no threat in grace period / Act 5; one active
  threat; strike refused until two signs; time-skip reschedule; damage resolution vs firewall
  tier; backtrace stops at the first node with no log; attacker choice from heat table.
* **Smoke mode `defense`**: `UPLINK_SMOKE_C1=intrusion|backtrace|flood` forces a threat with
  recon shortened to 20 real seconds; screenshots of the monitor during recon, the intrusion bar,
  and the damage list; then save, load, and check the threat stage is the same.
* **Save/load**: mid-recon and mid-strike round trip; loading an older save without the block
  gives "quiet" and no threat.
* **Manual playtest**: agent at Uplink rating "Experienced" with high corp heat plays 10 game days
  on Agent preset: expect 1 to 3 threats, each announced, none unfair. Report counts in the PR.
