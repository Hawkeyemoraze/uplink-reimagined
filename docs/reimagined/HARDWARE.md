# Hardware (HW)

> **TL;DR** Modern gateway hardware (multi-core CPUs, GPUs, RAM sticks, storage, power and cooling) with fictional brands. Players read *For players*; modders and devs see the rest. Original design: `design/HW_HARDWARE_OVERHAUL.md`.

Modern gateway hardware: multi-core processors, graphics cards for cracking, and RAM sticks.
Design and the planned follow-ups (storage tiers, running costs, heat, CPU presets):
[design/HW_HARDWARE_OVERHAUL.md](design/HW_HARDWARE_OVERHAUL.md). All brands are fictional.

## For players

A new agent's gateway (Kestrel K3 1300 quad-core, 2 x 4 GB DDR3-1333, no graphics card) runs
every program exactly as fast as the original game's 60 GHz starter.

**Processors.** A chip has cores, threads and a clock speed. Its *rating* is its total power.
One program can only use so many cores: 16 for file, log and utility tools, 32 for bypassers and
LAN tools, 128 for the crackers. So a 16-core desktop chip at 5.7 GHz runs one Log Deleter faster
than a 96-core workstation chip, and the workstation chip runs ten programs at full speed where
the desktop chip has to share. The CPU bar shows a program that cannot use more as held at its
cap; the rest of the CPU goes to the other programs, or idles.

**Graphics cards.** Password Breaker, Dictionary Hacker, Decrypter and Decypher get the cards'
*cracking power* on top of their CPU share, split evenly between the crackers that are running.
A gateway has a number of graphics slots; a new card takes a free slot or replaces the weakest.

**RAM.** Bought one stick at a time. Every stick in a gateway must be the same generation and
speed; sizes can be mixed (1x8, 2x8, 4x8, 2x16 ...). A gateway takes one generation and has a
fixed number of slots. With the slots full, a bigger stick replaces the smallest one. A stick
of another speed replaces the whole set (the shop text says so, and a mail lists what came out).

* Total GB decides how many programs run at once: the Task Manager limit (8, or 10/13/16 with a
  Scheduler) plus 2 for every doubling above 8 GB (12 GB +1, 16 GB +2, 32 GB +4, 64 GB +6 ...).
* Speed makes everything a little faster: DDR3-1600 +3%, DDR4-3200 +14%, DDR5-6000 +25%,
  DDR5-8600 +32% over the DDR3-1333 starter.

**Storage.** The memory banks (Gq) hold your files as before; the shop now lists them under
*Storage* together with drives. A gateway starts on a hard disk. A drive replaces it (files are
kept) and speeds up local file work: SATA SSD x1.8 (6,000c), NVMe Gen3 x3 (18,000c), NVMe Gen4
x5 (45,000c), NVMe Gen5 x8 (140,000c). Local copies, local deletes and Defrag take that much
less time.

**Bandwidth.** A download waits on the modem for 70% of its time and on the drive for the
rest, so a 10 Gq/s modem on a hard disk downloads 2.7 times faster than the starter, and 7.7
times faster with an NVMe Gen4 drive as well. A botnet flood (C7) lasts longer on a fast line:
x0.8 at 1 Gq/s, x1.0 at 5, x1.25 at 10.

**Auto-arrange.** The Memory screen has an *Auto-arrange* switch (on for new agents, off for
agents from older saves). When on, a file that fits the free space but not any single gap makes
the banks close up first, and deleting a file closes the gap it leaves, so Defrag is not
needed. Nothing moves while another file tool (copier, deleter, decrypter, defrag) is working.

**Power and heat.** Processors and graphics cards draw power: a fifth of their rated watts
when idle, all of it under load, plus 15 W for the rest of the gateway.

* *Power supply.* Every gateway comes with a 450 W supply. The shop will not fit a processor or
  graphics card that would take the gateway past what its supply delivers at full load; buy a
  bigger supply first (Hardware market, **Power**: 650 W for 600c up to a 10 kW rack unit).
* *Cooling.* Every gateway cools 200 W on its own. If the gateway draws more than its cooler
  handles for a minute, it overheats and slows down to `cooling / draw` of its speed (never
  below 40%) until the load drops or you fit a better cooler (Hardware market, **Cooling**:
  tower air 350 W, liquid 500 W, custom loop 900 W, chilled rack 2 kW, immersion tank 5 kW,
  cryo plant 10 kW). The Gateway panel shows `OVERHEATING` and a mail warns you. Only what is
  running counts, so a hot rig that idles is fine.
* *The bill.* Power is metered and billed once a week from your current account: 20c per kWh
  above the 2 kWh a day included in the rental, plus the cooler's upkeep (2c to 400c a day).
  The starter gateway never pays. A mid-game ZION pays about 120c a week idle and 1,300c flat
  out; the dream rig 3,000c idle and 11,500c flat out. The bill never overdraws the account:
  what cannot be paid becomes a debt that is collected as soon as there is money, and no
  hardware is fitted while you owe. The difficulty knob *Gateway power bills* scales it.
* The Gateway panel shows `Power: 470 W max, supply 650 W, cooling 500 W` and the last bill.
* Agents from before this change get the supply and cooler their gateway needs, once, free.

**CPU presets.** With a Task Manager Scheduler fitted, the toolbar gets a **CPU** button. Set
the CPU bar the way you like it for a job (say Password Breaker 80%, Trace Tracker 20%), type
a name and press *Save current split*. One click on the preset brings that split back later.
Up to six presets are kept with the agent.

* A preset holds each tool it names at its share (the Scheduler's pins). If only some of its
  tools are running they use the whole CPU in the same proportion; tools it does not name
  share what is left, and always get at least 6% each.
* It stays active: start or stop a program and the split is worked out again. *Preset off*
  takes the pins off.
* The Script Daemon takes `cpu preset <name>` (or its number) and lists them with
  `cpu presets`, so a macro or a `when trace 50` rule can switch split for you. Dictating a
  split to the daemon (`cpu breaker 60`) or `cpu off` ends the active preset.

**Gateways are platforms.**

| Gateway | CPU sockets | RAM | RAM slots | Graphics slots |
|---|---|---|---|---|
| ALPHA, ALPHA /CPU | KS1 H11 | DDR3 | 2 | 1 |
| ALPHA /MEMORY, VIRTUANET | KS1 H11 | DDR3 | 4 | 1 |
| KRONOS 80-860 | KS4 H14 | DDR4 | 2 | 2 |
| ZION-780 | KS4 H14 KX4 | DDR4 | 4 | 2 |
| UNITY | KS5 H17 KX5 | DDR5 | 4 | 2 |
| AM-CORE File Server | KX4 HS3 | DDR4 | 8 | 1 |
| OMEGA | HS3 KX5 | DDR5 | 8 | 4 |
| TRINITY-1686a | KS5 H17 KX5 HS3 | DDR5 | 8 | 4 |

The shop dims parts that do not fit and says why. The gateway purchase screen lists the
platform. When you change gateway, parts that do not fit are removed (a mail lists them); if
no processor or no RAM would be left, Uplink fits the cheapest one that works for free.

**Old saves.** On load, each `CPU ( n Ghz )` is replaced by the closest modern chip the gateway
takes, keeping the total rating (three Turbo 200s in a ZION become three K7 2750s; sixteen in
an OMEGA become a few server chips). RAM is fitted, the hardware market is refreshed, and a mail
explains the change. Multi-CPU rigs keep their total power but one program can no longer use
all of it.

### Measured pace (smoke mode `hardware`)

Ticks a second, from the real task manager (`HWSIM` lines in `debug.log`). The original start
is 60; the original best gateway was 1600 to 3200 for everything.

| Rig | One tool | One cracker | 8 tools together | Programs |
|---|---|---|---|---|
| start (ALPHA, K3 1300, 8 GB) | 60 | 60 | 60 | 8 |
| + Radiant R7 360 (2,500c) | 60 | 150 | 60 | 8 |
| ALPHA maxed (h7-4770, 16 GB DDR3-1866, GTR 950) | 112 | 262 | 112 | 10 |
| KRONOS (K7 2750 + K5 2650, 32 GB DDR4, GTR 1070) | 347 | 838 | 418 | 12 |
| ZION (K9 3970 + h9-9950, 64 GB DDR4-3600, RTR 2080) | 501 | 1,833 | 933 | 14 |
| UNITY (K9 7970 + K7 7850, 128 GB DDR5-6000, RTR 3090) | 807 | 3,865 | 1,464 | 16 |
| TRINITY (2 x K9 7970 + Bastion 8495, 192 GB, 2 x RTR 4090) | 815 | 14,165 | 4,161 | 17 |
| dream (2 x Forge Pro + K9 7970, DDR5-8600, 2 x Titanus + 2 x 4090) | 851 | 40,584 | 6,812 | 17 |

(Programs are with no Task Manager Scheduler; a tier 3 Scheduler adds 8.)

Power for the same rigs, each with the smallest supply and cooler that cover it:

| Rig | Full load | Supply | Cooling | Week idle | Week at quarter load | Week flat out |
|---|---|---|---|---|---|---|
| start | 80 W | stock 450 W | stock 200 W | 0c | 0c | 0c |
| + Radiant R7 360 | 180 W | stock | stock | 0c | 0c | 325c |
| ALPHA maxed | 189 W | stock | stock | 0c | 4c | 355c |
| KRONOS | 335 W | stock | tower 350 W | 14c | 214c | 860c |
| ZION | 470 W | 650 W | liquid 500 W | 118c | 424c | 1,341c |
| UNITY | 655 W | 850 W | loop 900 W | 340c | 771c | 2,061c |
| TRINITY | 1,605 W | 2,000 W | chilled rack | 1,259c | 2,327c | 5,533c |
| dream | 3,185 W | 4 kW rack | immersion tank | 2,951c | 5,081c | 11,472c |

The dream rig on the stock cooler runs at 40% speed.

## For code and mods

* Parts: `uplink/content/data/hardware/modern.json` (`spec` objects). Rules, tool thread
  classes, GPU tools and gateway platforms: `uplink/content/data/hwmodel/base.json`. Both merge
  by name across mods like the other data folders.
* `reimagined/hardware/hwmodel.*`: pure rules (`ri_hw_tests`). `RiHwModel::Rig` adds up a list
  of part names; `ToolCap`, `RiHwGpuSplit`, `AddRam`, `Fits`, `RiHwFixGateway`.
* `reimagined/hardware/hwgame.*`: the game side. Hooks: `TaskManager::Update`
  (`RiHwTaskCycle`), `TaskManager::CheckCanRun` (`RiHwProgramBonus`), `InstallHardwareEvent`
  (`RiHwInstall`), the hardware shop (`RiHwCanBuy`), `Gateway::ExchangeGatewayComplete`
  (`RiHwOnGatewayChanged`), `Game::Load` / `NewGame`.
* `lib/vanbakel`: `SvbSetHardwareLimits ( pid, ceiling, bonus )`. The ceiling joins the A7
  ceiling in the solver; the bonus is extra ticks per cycle (graphics cards).
* Parts are saved as names in `Gateway::hardware`, so the save format is unchanged. Hardware
  types: `gpu` 9, `ram` 10, `storage` 11 (`value` = 10 x speed factor), and the original
  `cooling` 3 and `power` 6 (`value` = watts; a cooler's `spec.upkeep` is credits a day). The
  save block `"HW.state"` (v2) holds the auto-arrange switch, the power debt, the last bill
  and the running week's meter.
* Power and heat: `RiHwModel::Draw`, `Throttle`, `Bill`, `AfterInstall`, `PowerFit` (pure). A
  tick (`core/hooks.h`) follows the game clock and calls `PowerStep`: metering, the heat
  timer, the weekly bill (`x RiDiff ( "hw_power_cost" )`, `data/difficulty/hw.json`) and debt
  collection. `RiHwTaskCycle` multiplies CPU and GPU ticks by `RiHwThrottle ()`. Rules
  (`base_watts`, `idle_share`, `stock_cooling_watts`, `stock_psu_watts`, `credits_per_kwh`,
  `free_kwh_per_day`, `throttle_min`, `throttle_delay_seconds`) are in `hwmodel/base.json`.
* Storage hooks: `RiHwCopyTicks` (File Copier), `RiHwLocalTicks` (File Deleter, Defrag),
  `RiHwFindPlacement` / `RiHwAfterLocalDelete` (auto-arrange, `DataBank::Compact`),
  `RiHwFloodFactor` (C7 flood length). The network share of a download is
  `rules.copy_network_share` in `hwmodel/base.json`.
* CPU presets: `reimagined/hardware/hwpresets.*` (pure store, capture and plan, in
  `ri_hw_tests`) and `hwpresets_game.cpp` (save block `"HW.presets"`, a tick that re-plans
  when the task list changes, the panel, HUD button). The daemon reaches it through
  `DaemonHost::CpuPreset` / `CpuPresetOff`.
* A tool added by a mod is `light` and uses no GPU until a `hwmodel` file lists it:
  `{ "tools": [ { "name": "My_Cracker", "class": "heavy", "gpu": true } ] }`.
* To retune: prices and specs in `modern.json` (keep CPU `value` equal to the computed rating;
  the unit test checks it), everything else in `hwmodel/base.json`. Run
  `tools/ci/smoke-linux.sh build/linux/bin build/smoke hardware` and read the `HWSIM` lines.
