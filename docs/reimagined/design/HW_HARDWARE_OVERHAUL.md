# HW: Hardware overhaul (modern CPUs, GPUs, RAM, storage, running costs)

> **TL;DR** Design spec for the hardware overhaul: modern CPUs, GPUs, RAM, storage, running costs, heat and CPU presets. Slot `RI_SLOT_HW`, save block `HW.state`. For what was built and how to play it, read `../HARDWARE.md` instead.

Contents: [1. Goals and limits](#1-goals-and-limits) · [2. CPUs](#2-cpus) · [3. GPUs](#3-gpus) · [4. RAM](#4-ram) · [5. Gateway platforms](#5-gateway-platforms) · [6. Storage, files and bandwidth (approved follow-ups; built)](#6-storage-files-and-bandwidth-approved-follow-ups-built) · [7. Old saves and the shop](#7-old-saves-and-the-shop) · [8. Running costs and heat (built)](#8-running-costs-and-heat-built) · [9. CPU presets (built)](#9-cpu-presets-built) · [10. Rebalance and verification](#10-rebalance-and-verification) · [11. PR plan](#11-pr-plan) · [12. Strings](#12-strings)

Owner request: hardware should reflect the leaps of the mid and late 2010s. CPUs range from
budget quad-cores to many-core workstation chips, graphics cards become the dominant cracking
tool, and RAM goes from DDR3 (16 GB was luxury) to DDR5-8600 (near unobtainable). The owner
also approved the resource-management follow-ups: storage tiers and auto-arranged files,
bandwidth that matters, running costs and heat, and saved CPU presets.

Slot: `RI_SLOT_HW` (32, appended to `reimagined/core/ids.h`). Save block: `"HW.state"`.
Code: `uplink/src/reimagined/hardware/`. Data: `uplink/content/data/hardware/*.json` (parts) and
`uplink/content/data/hwmodel/*.json` (rules, gateway platforms). All brand and product names
are fictional.

## 1. Goals and limits

* **Early game keeps the original pace.** A new agent's gateway runs every tool exactly as fast
  as the original 60 GHz start. All new mechanics only change things once the player buys parts.
* **Two axes of CPU power.** Cores decide how many tools run at full speed at once; per-core
  speed (clock x IPC) decides how fast one tool runs. A 16-core desktop chip beats a 64-core
  workstation chip on a single log deletion; the workstation wins when ten tools run at once.
* **GPUs own cracking.** Password Breaker, Dictionary Hacker, Decrypter and Decypher get the
  GPU's throughput on top of the CPU. A mid-range card more than doubles cracking speed; a
  flagship card is ten times any CPU.
* **RAM decides how many tools can be loaded**, and its speed adds a few percent to everything.
* **The top parts feel near unobtainable**: priced at or above a whole late-game gateway.
* **No save format change.** Parts are stored as hardware names in the existing
  `Gateway::hardware` list. Old saves are migrated on load (section 7).
* **Gateway pictures and layouts stay.** Gateways become *platforms* (socket, RAM generation,
  GPU slots); the original `gatewaydefs.txt` and images are untouched.
* No UI renderer files (`lib/gucci`, `lib/eclipse`, `app/opengl*`) are changed.

## 2. CPUs

A CPU row carries a `spec` object:

```json
{ "name": "Kestrel K7 2750", "type": "cpu", "value": 218, "cost": 11000, "size": 0,
  "spec": { "socket": "KS4", "cores": 8, "threads": 16, "ghz": 4.3, "ipc": 1.15 },
  "description": [ ... ] }
```

Arithmetic (`hwmodel.cpp`, pure, unit tested):

* `core rate = ghz x ipc x 4.4118` (this makes the starter quad-core exactly 60).
* `total = core rate x ( cores + 0.25 x ( threads - cores ) )`. An SMT thread is worth a quarter
  of a core. `value` in the row is this total (rounded), so `Gateway::GetCPUSpeed` and the
  "replace the slowest CPU" logic keep working.
* Every installed CPU adds `cores` full slots and `threads - cores` quarter slots to one pool.
* **Per-tool cap**: a tool can use at most N slots (its *thread class*), taking the best
  slots first. Classes (data, `hwmodel/base.json`):
  `light` 16 slots (file, log, utility tools), `medium` 32 (bypassers, disablers, LAN tools),
  `heavy` 128 (crackers). Anything unknown (mods) is `light`.
* The game feeds the cap into the A7 solver as an automatic **ceiling** per task
  (`cap / total`), so CPU that a capped task cannot use flows to the others, and when every task is
  capped the rest idles (shown in the CPU bar as idle). A task held at its hardware cap is not
  "starved".
* RAM speed multiplies every CPU rate (section 4).

| CPU | Socket | C/T | GHz | Total | Light cap | Cost |
|---|---|---|---|---|---|---|
| Halcyon Celer G1830 | H11 | 2/2 | 2.8 | 22 | 22 | 250 |
| **Kestrel K3 1300** (start) | KS1 | 4/4 | 3.4 | 60 | 60 | 1,000 |
| Halcyon h5-4670 | H11 | 4/4 | 3.9 | 76 | 76 | 2,200 |
| Kestrel FX-8370 Octo | KS1 | 8/8 | 4.2 | 96 | 96 | 3,500 |
| Halcyon h7-4770 | H11 | 4/8 | 4.4 | 106 | 106 | 5,000 |
| Kestrel K5 2650 | KS4 | 6/12 | 3.9 | 148 | 148 | 7,000 |
| Kestrel K7 2750 | KS4 | 8/16 | 4.3 | 218 | 218 | 11,000 |
| Halcyon h9-9950 | H14 | 8/16 | 5.0 | 264 | 264 | 16,000 |
| Kestrel K5 7650 | KS5 | 6/12 | 5.3 | 262 | 262 | 22,000 |
| Kestrel K9 3970 | KS4 | 16/32 | 4.7 | 538 | 430 | 30,000 |
| Kestrel K7 7850 Cache | KS5 | 8/16 | 5.0 | 363 | 363 | 38,000 |
| Halcyon h9-13950 | H17 | 24/32 | 5.8 | 863 | 531 | 55,000 |
| Kestrel K9 7970 | KS5 | 16/32 | 5.7 | 803 | 642 | 70,000 |
| Kestrel Forge 2970 | KX4 | 32/64 | 4.2 | 850 | 340 | 90,000 |
| Halcyon Bastion 8290 | HS3 | 28/56 | 4.0 | 708 | 324 | 110,000 |
| Kestrel Forge 3980 | KX4 | 64/128 | 4.3 | 1,968 | 394 | 220,000 |
| Halcyon Bastion 8495 | HS3 | 60/120 | 3.5 | 1,675 | 357 | 400,000 |
| Kestrel Forge Pro 7980 | KX5 | 96/192 | 5.1 | 4,308 | 574 | 750,000 |

For comparison the original top single chip was 200 GHz for 12,000c, and the K7 2750 keeps that
place in the curve. Sockets: `KS1`/`H11` DDR3-era desktop, `KS4`/`H14` DDR4 desktop,
`KS5`/`H17` DDR5 desktop, `KX4`/`KX5` Forge workstation, `HS3` Bastion server.

## 3. GPUs

Type `gpu` (hardware type 9). `value` = cracking throughput (ticks per second at full load).
GPU throughput is split evenly between the running GPU tools and **added** to their CPU ticks
(`SvbAddProgress`, a new vanbakel call; the CPU share is unchanged). With no GPU tool running
the card idles. GPU slots per platform; buying one when the slots are full replaces the weakest.

| GPU | Cracking | VRAM | Cost |
|---|---|---|---|
| Vertex GT 720 | 40 | 1 GB | 1,200 |
| Kestrel Radiant R7 360 | 90 | 2 GB | 2,500 |
| Vertex GTR 950 | 150 | 2 GB | 4,000 |
| Kestrel Radiant RX 580 | 320 | 8 GB | 7,000 |
| Vertex GTR 1070 | 420 | 8 GB | 10,000 |
| Vertex GTR 1080 Ultra | 650 | 11 GB | 16,000 |
| Vertex RTR 2080 | 900 | 8 GB | 24,000 |
| Kestrel Radiant RX 6900 | 1,500 | 16 GB | 40,000 |
| Vertex RTR 3090 | 2,400 | 24 GB | 70,000 |
| Vertex RTR 4090 | 5,200 | 24 GB | 160,000 |
| Vertex Titanus H100 (datacenter) | 12,000 | 80 GB | 900,000 |

GPU tools: `Password_Breaker`, `Dictionary_Hacker`, `Decrypter`, `Decypher` (data list, mods may
add). C7 botnet/crypto income is not GPU-driven in this pass (follow-up note in section 11).

## 4. RAM

Type `ram` (hardware type 10). **RAM is bought one stick at a time** (owner decision):
`value` = GB of one stick; `spec`: `{ "gen": 4, "mts": 3200 }`.

* Every stick in a gateway must be the **same generation and speed**. Sizes may be mixed
  (1x8, 2x8, 4x8, 1x16, 2x16 ...).
* A gateway takes **one generation** and has a number of **RAM slots** (section 5).
* Buying a matching stick uses a free slot. With the slots full it replaces the smallest stick
  (refused if it is not bigger). A stick of another speed replaces the whole set; the shop
  text says so and a mail lists what was removed.
* **Programs loaded at once** = Task Manager tier limit (A7: 8/10/13/16) **+ RAM bonus** from
  the total: `floor ( 2 x log2 ( GB / 8 ) )`, never below -2. 8 GB +0, 12 GB +1, 16 GB +2,
  32 GB +4, 64 GB +6, 128 GB +8, 512 GB +12.
* **Speed factor** on every CPU rate: `( MT/s / 1333 ) ^ 0.15`, so the starter sticks are exactly
  1.0. DDR3-1600 1.03, DDR4-3200 1.14, DDR5-6000 1.25, DDR5-8600 1.32.

| Stick | GB | Gen | MT/s | Cost |
|---|---|---|---|---|
| Coreline 4 GB DDR3-1333 (start: two) | 4 | 3 | 1333 | 200 |
| Coreline 8 GB DDR3-1333 | 8 | 3 | 1333 | 900 |
| Coreline 4 GB DDR3-1600 | 4 | 3 | 1600 | 500 |
| Coreline 8 GB DDR3-1600 | 8 | 3 | 1600 | 1,500 |
| Valkyr 8 GB DDR3-1866 | 8 | 3 | 1866 | 3,000 |
| Coreline 8 / 16 GB DDR4-2400 | 8 / 16 | 4 | 2400 | 1,500 / 3,200 |
| Valkyr 8 / 16 / 32 GB DDR4-3200 | 8 / 16 / 32 | 4 | 3200 | 2,200 / 4,500 / 9,500 |
| Valkyr 16 / 32 GB DDR4-3600 | 16 / 32 | 4 | 3600 | 7,000 / 14,000 |
| Coreline 64 GB DDR4-2933 ECC | 64 | 4 | 2933 | 20,000 |
| Coreline 16 / 32 GB DDR5-4800 | 16 / 32 | 5 | 4800 | 6,000 / 13,000 |
| Valkyr 16 / 32 GB DDR5-6000 | 16 / 32 | 5 | 6000 | 10,000 / 21,000 |
| Valkyr 32 / 48 GB DDR5-6400 | 32 / 48 | 5 | 6400 | 30,000 / 48,000 |
| Coreline 64 / 128 GB DDR5-5600 ECC | 64 / 128 | 5 | 5600 | 55,000 / 120,000 |
| Valkyr Apex 24 / 48 GB DDR5-8600 | 24 / 48 | 5 | 8600 | 150,000 / 320,000 |

Two 8 GB DDR3-1600 sticks (16 GB, the old luxury) cost 3,000c. Eight Apex 48 GB sticks in a
TRINITY cost 2.56 million.

## 5. Gateway platforms

`hwmodel/base.json` maps each gateway (by its `gatewaydefs.txt` name) to a platform. Unknown
gateways (mods) get a permissive default: every socket, DDR4, 4 RAM slots, 1 GPU slot per two
CPU slots (minimum 1).

| Gateway | Sockets | RAM | RAM slots | GPU slots |
|---|---|---|---|---|
| ALPHA, ALPHA /CPU | KS1 H11 | DDR3 | 2 | 1 |
| ALPHA /MEMORY, VIRTUANET R-Access | KS1 H11 | DDR3 | 4 | 1 |
| KRONOS 80-860 | KS4 H14 | DDR4 | 2 | 2 |
| ZION-780 | KS4 H14 KX4 | DDR4 | 4 | 2 |
| UNITY High-Security | KS5 H17 KX5 | DDR5 | 4 | 2 |
| AM-CORE File Server | KX4 HS3 | DDR4 | 8 | 1 |
| OMEGA Parallel Supercomputer | HS3 KX5 | DDR5 | 8 | 4 |
| TRINITY-1686a | KS5 H17 KX5 HS3 | DDR5 | 8 | 4 |

* The shop dims parts that do not fit the current gateway and refuses them with the reason
  ("needs socket KS5", "this gateway takes DDR4 only").
* `InstallHardwareEvent` checks again on install (the gateway may have changed) and refunds.
* **Changing gateway** (`Gateway::ExchangeGatewayComplete`): parts that do not fit are removed
  and listed in a mail. RAM over the slot count loses its smallest sticks. If no CPU or no RAM
  would remain, Uplink fits the cheapest compatible one free of charge and says so. GPUs over
  the slot count are removed weakest first.
* The gateway purchase screen adds the platform: sockets, RAM generation and slots, GPU slots.

## 6. Storage, files and bandwidth (approved follow-ups; built)

**Storage tiers.** The original "memory" (Gq banks for files) is listed as **Storage** in the
shop and the Gateway panel. A new single-item type `storage` (11) selects the drive: none =
hard disk (x1.0), `SATA SSD` (x1.8, 6,000c), `NVMe Gen3` (x3, 18,000c), `NVMe Gen4` (x5,
45,000c), `NVMe Gen5` (x8, 140,000c). The factor divides the ticks of local file work: local
copies, File Deleter on local files and Defrag.

**Bandwidth matters.** A download takes `base x ( 0.7 / bandwidth + 0.3 / drive )`: equal to the
original at the start (1 Gq/s, hard disk), and neither a modem nor a drive alone removes the
wait. C7 botnet floods last `x clamp ( 0.75 + 0.05 x bandwidth, 0.8, 1.25 )`.

**Auto-arrange.** The Memory screen has an "Auto-arrange" switch (on for new agents, off for
old saves, stored in `"HW.state"`). With it on, a copied file that fits the free space but no
single gap makes the banks close up first, and a local delete closes its gap. Nothing moves
while another file tool is running (their memory indexes would go stale).

Not built: ransom data exfiltration (C7 has no data-theft step to time yet; noted as a C7
follow-up) and modem renames.

## 7. Old saves and the shop

On load (`RiHwOnGameLoaded`, one call at the end of `Game::Load`) and after any hardware
change:

1. **Legacy CPUs** (`CPU ( 20 Ghz )` ... `CPU ( Turbo 200 Ghz )`) stay in the data as hidden
   rows (`"legacy": true`, never sold) so nothing asserts. Each gateway's legacy CPUs are
   replaced: pick the compatible new CPU whose total is closest to the legacy chip's GHz, then
   install `max ( 1, round ( old total / new total ) )` copies, never more than there were
   legacy chips. So `CPU ( 60 Ghz )` becomes a Kestrel K3 1300, `CPU ( Turbo 200 Ghz )` in a
   ZION becomes a K7 2750, and an OMEGA with 16 x 200 GHz becomes 5 Bastion 8290 (similar total,
   far more parallel, less per tool).
2. **No RAM installed**: fit two sticks (one if the gateway has one slot) of the largest
   compatible stick costing at most 4% of the gateway's price (at least the cheapest
   compatible stick). ALPHA gets the 2 x 4 GB DDR3 starter.
3. **No storage item**: HDD.
4. **Shop resync**: Uplink's hardware sale list is rebuilt from the data whenever it differs
   (legacy rows dropped, new rows added). Pending install events own a copy of their sale, so
   rebuilding is safe. This also gives old agents the A7 Scheduler items they never saw.
5. A one-time mail "Your gateway has been upgraded to modern equivalents" lists what changed
   (flag in `"HW.state"`).

New agents start with Kestrel K3 1300, 2 x Coreline 4 GB DDR3-1333, HDD, no GPU.

## 8. Running costs and heat (built)

* Every CPU and GPU has `watts` in its spec (CPU 35 to 350, GPU 20 to 700). **Power draw** =
  15 W base + each part's watts x (0.2 idle + 0.8 x load). CPU load is the share of the
  processors the running tools can use; GPU load is 1 while a GPU tool runs.
* **Power supply** (`power`, type 6, value = watts): stock 450 W, then 650 W / 850 W / 1200 W /
  1600 W / 2000 W Titanium / 4 kW and 10 kW rack units. The shop refuses a CPU or GPU that
  would take full-load draw past the supply.
* **Cooling** (`cooling`, type 3, value = watts, `spec.upkeep` credits a day): stock 200 W,
  tower air 350 W, liquid 500 W, custom loop 900 W, chilled rack 2 kW, immersion tank 5 kW,
  cryo plant 10 kW. If draw exceeds cooling for 60 game seconds the rig **throttles**: CPU and
  GPU rates scale by `cooling / draw` (minimum 0.4) until the draw has been back under for as
  long. The Gateway panel shows it and a mail warns (at most once a game day).
* **Bill**: weekly (daily would flood the bank statement), from the current account, as
  "Gateway power and cooling": 20c per kWh above 2 kWh a day, plus upkeep, x the C6 knob
  `hw_power_cost` (story 0.5, veteran 1.25, elite 1.5). Never overdraws: the shortfall is a
  debt, collected hourly once there is money; no hardware is fitted while a debt stands.
* The starter rig (80 W flat out) never pays and never overheats, and neither does an ALPHA
  with its first graphics card. Measured numbers are in `HARDWARE.md`.
* Saves from before this pass get the supply and cooler they need once, free (`PowerFit`).
* Changed from the first draft: weekly instead of daily billing, a free allowance instead of
  a small starter bill, stock cooling 200 W so a first GPU needs no cooler, bigger top-end
  supplies and coolers because sixteen-processor gateways exist. `hw.price_mult` is not built.

## 9. CPU presets (built)

* Up to 6 named presets of the CPU split: for each tool name, the share it had. Stored in the
  save block `"HW.presets"`.
* A **CPU** toolbar button (shown once a Task Manager Scheduler is fitted, the same gate as
  pins) opens a panel: type a name, *Save current split*, then one click applies a preset.
* Applying holds each named tool at its share (A7 floor = ceiling). The plan adapts to what
  is running: only the preset's tools, and they fill the CPU in proportion; other tools
  running, and they keep what the preset leaves, at least 6% each. The preset stays active
  and is re-planned when a tool starts or stops.
* Script Daemon: `cpu preset <name>` and `cpu presets` (tier 1, part of the `cpu` verb).
* Changed from the first draft: a toolbar button and panel instead of a `P` button on the CPU
  bar (no edits to the bar's drawing code), and held shares instead of stored weights and
  separate pins, because holds are the one way to set several shares at once exactly.

## 10. Rebalance and verification

* A new smoke mode `hardware` drives the real engine headless: for a ladder of rigs (start,
  early GPU, mid DDR4, late DDR5 desktop, workstation, top) it times a fixed workload (crack a
  difficulty-5 password, delete 10 logs, bypass a proxy, decrypt a 6 Gq file, run 8 tools at
  once) and writes `HWSIM` lines to `debug.log`. Fails if the start rig differs from the
  original timings by more than 5%, or if any rung is slower than the one below it.
* Targets: start = original pace; first GPU (about 1 hour of early missions' pay) about 2x
  cracking; mid game (ZION, K7, 1070, 32 GB DDR4) about 4x single tool, 10x cracking; late
  game (TRINITY, K9 7970, 4090, 128 GB DDR5) about 10x single tool, 80x cracking, 26 programs.
* Price check against payments: early missions 1-3k, so first upgrades cost a few missions;
  late-game gateways 80-125k; the flagship GPU (160k), Forge Pro (750k), Titanus (900k) and
  a set of DDR5-8600 sticks (150-320k each) are each worth more than a late gateway.
* C6 difficulty: `hw.price_mult` knob (Easy 0.8, Normal 1.0, Hard 1.25) on all hardware
  prices; `hw_power_cost` on the power bill (built; `hw.price_mult` is not).
* NG+ keeps nothing hardware-related (same as now).

## 11. PR plan

1. This spec.
2. **Core**: data (CPUs, GPUs, RAM, platforms), `hwmodel` (pure, `ri_hw_tests`), task manager
   wiring (per-tool caps, GPU progress, RAM program slots), shop types and compatibility,
   install event, gateway exchange, HW screen text, old-save migration and shop resync.
3. **Verification**: `hardware` smoke mode, rebalance pass, numbers recorded in `HARDWARE.md`.
4. **Storage and bandwidth**: storage tiers, auto-arrange, modem names, C7 flood/exfil scaling.
5. **Running costs and heat**: watts, cooling, PSU, weekly bill, throttling.
6. **CPU presets**: data, Task Manager button, Daemon verb.

Follow-ups (not in this series): GPU-driven crypto mining income for C7/C8, GPU memory limits on
hash tables, second-hand market for parts.

## 12. Strings

`UT("reimagined.hw.<area>_<item>", ...)`: shop compatibility reasons, HW screen lines (cores,
threads, GPU, RAM, storage, power, heat), mails (migration, removed parts, bill), CPU preset UI.
Part names and descriptions are data (English, optional `"key"`).
