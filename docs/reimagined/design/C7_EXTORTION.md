# C7 extortion: the five-stage ransom case

Owner request (2026-12-05): turn the lock-and-wait Ransomware tool (`C7_CYBERCRIME.md`, section 2)
into a heist with a data-theft stage, so bandwidth, drive, memory and CPU matter. The owner chose
the nine options below. Everything here is game mechanics inside Uplink's fiction: files, timers,
credits, heat and odds. No tool models a real-world technique.

Code: `uplink/src/reimagined/c7/extortion.*` (pure rules, no engine dependencies). Tuning:
`data/c7/extortion.json` (section `extortion`, merged by key like every data file). Tests:
`ri_c7x_tests` (`tests/reimagined/test_extortion.cpp`), which include the pacing simulation in
section 8. Strings will live under `reimagined.c7x.*`.

## 1. Owner decisions

| # | Decision | Chosen |
|---|---|---|
| 1 | How data is stolen | The ordinary File Copier into gateway memory; a rented drop server is a later upgrade |
| 2 | Negotiation screen | A Ransom Desk task window, plus mails in the company's voice |
| 3 | Encryption | Timed, sped up by CPU |
| 4 | Leak after being paid | Allowed, with a credibility penalty |
| 5 | Incident-response contracts | For NPC victims and for the player's own victims |
| 6 | NPC ransomware gangs | In this feature |
| 7 | Marked payments when the feds are involved | Yes |
| 8 | Payout ceiling | Raised to 80,000 for high-leverage cases |
| 9 | Existing profiles | **New profiles only.** Older profiles keep the section 2 tool of `C7_CYBERCRIME.md` unchanged |

## 2. The flow

1. **Recon.** With admin on a company machine the tool shows a case file: size, industry, security,
   valuation, a data-value estimate, and three unknowns the player can fill in by reading files on
   the company's machines: backups (None, Stale, Nightly, Offsite), cyber insurance (none, capped,
   generous) and an incident-response retainer. `RiExtEstimateBand` gives the expected payout band
   and `RiExtSuggestDemand` the suggested opening demand; both narrow as unknowns are filled in.
2. **Exfiltration (optional).** Valuable files are copied to the gateway with the File Copier, so
   the time follows the hardware formula `base x (0.7 / bandwidth + 0.3 / drive)` and the data has
   to fit in memory. Each file has a kind (customer records, trade secrets, financials, executive
   mail, research) and a value. **Leverage** = value taken / valuable data on the machine.
   Each Gq copied from a monitored system has a `transfer_alarm_per_gq` (2 %) x security / 3 chance
   of being noticed (halved during a botnet flood), which starts or speeds up the trace.
3. **Encryption.** A timed job: `encrypt_seconds_min..max` (30 to 90 game seconds on the starter
   rig, by machine size) / `encrypt_tier_speed`, never under 15 s, sped up by CPU like any tool.
   Disconnecting early gives a partial lock (restore x2). From V2 the player can also wipe the
   backups (`wiped_backups`: restore x0.9 at V2, x0.5 at V3; V1 cannot).
4. **Negotiation.** One round every `round_hours` (4) until the deadline the player picked
   (24, 48 or 72 hours). See section 3.
5. **Leaks.** Data from a case that did not pay can be published, sold on the Exchange or sold
   to a rival; or the player can threaten first for one more 12-hour window. See section 5.

## 3. Negotiation

The company has a hidden **reserve**, the most it will pay right now:

    reserve = reserve_base (15,000) x size (0.5..2.0) x valuation (0.6..2.0) x tier_mult (1.0/2.0/2.9)
            x ( lock_weight (1.0) x lock x machine_mult  +  leak_weight (0.3) x leverage x sensitivity )
            x insurance (1.0/1.3/1.6) x lifestyle pay modifier x credibility x payment knob

`lock` is 1 minus the restore progress, so the reserve of a lock-only case melts as the backups
come back, and stolen data keeps a floor under it. `machine_mult`: file server 1.0, mainframe 1.3,
internal services 0.8. Feds involved x0.7; proof file sent x1.1; public threat x1.25. The reserve
is capped at 45,000, or at 45,000 / 60,000 / 80,000 (V1 / V2 / V3) when leverage is 0.8 or more.

The company opens at 30 to 50 % of its reserve. Each round it closes
`concede` (15 %) x (1 + hours / deadline) of the gap to the lower of the demand and the reserve,
so pressure builds toward the deadline. It pays the demand outright once its offer is within 10 %
of it. A demand above twice the reserve gives it a 15 % chance per round to walk away.

Player moves (`RiExtMove`): hold; lower 20 % (the company concedes a third less next round);
raise 15 % (needs leverage 0.5, +10 % walk-away risk); send proof (once, needs data); accept the
current offer; extend 24 hours (once); walk away; and, after a refusal, threaten to leak.

A deal pays after 2 to 6 game hours, or 8 when an insurer pays.

## 4. Company responses

| Response | Rule |
|---|---|
| Refuse to talk | `refuse_base` 45 / 37 / 15 % by tool version, x (1 - 0.3 x leverage), +20 points for Expanding companies. Decided when the case opens, shown at the first round |
| Restore | `restore_rate` 3 % per hour x (1 + 0.15 x security) x 1.25 for large companies / `tier_resist` (1.0/1.2/1.4) x backup quality (None 0, Stale 0.5, Nightly 1.0, Offsite 1.5). A restored company with leverage under 0.3 closes the case |
| Incident-response team | 30 % (60 % for size 30+), arrives after 6 to 12 hours, restore x1.5. its arrival sweeps the machine (section 12) |
| Feds | 20 % at open; a company that had not called them does so 40 % of the time when a leak threat goes out; banks and Government always. Reserve x0.7 and a 30 % chance that the payment is **marked** |
| Refuse late | Once restore passes 70 % and leverage is under 0.3 |
| Banks and Government | Never pay (pay modifier 0); their data still sells |

## 5. Leaks and credibility

| Outlet | Pays | Effect |
|---|---|---|
| Publish | nothing | B5 shock `leak_shock_min..max` (0.5 to 0.9 by leverage x sensitivity), corp +10, feds +3 |
| Exchange | `sale_exchange` (0.10) x reserve_base x size x valuation x tier_mult x leverage x sensitivity | dirty money, corp +6 |
| Rival | `sale_rival` (0.14) x the same | dirty money, corp +8 |

**Credibility** (0 to 100, starts at 50): +5 for a paid case, -20 for leaking or selling after
being paid. Each 10 points from 50 moves every later reserve by 5 %.

A company that refused to talk answers a public threat 25 % of the time.

## 6. Consequences (applied by the engine side, PR 2 to 4)

Lock: corp +20 (x1.5 on a mainframe), shock `SYSTEM_SHUTDOWN` 0.4. Exfil noticed: corp +5.
Backup wipe: corp +5. Feds involved: feds +8. Leftover log at close: traced, as today. Every
payment and sale goes through `RiDirtyIncome`; a marked payment triples the tumbler's lead
chance for its batch and adds feds +2 a day while unlaundered.

## 7. Saves

New block `C7.extort` v1 (cases with their negotiation state and stolen file names, and the
player's credibility), written by `RiExtSave`. It is registered and used only in profiles created
with this feature; `C7.ransom` v1 is untouched, so older profiles load and play as before. No
fields are added to vanilla `Save()/Load()`.

## 8. Pacing (`ri_c7x_tests`, Agent difficulty, 20,000 cases per row)

Yardstick as in `C7_CYBERCRIME.md`: credits per break-in against a contract's mid pay at the stage
the tool is bought. Simulated companies: security 1 to 5, size 5 to 40, half at median valuation,
backups None 15 % / Stale 25 % / Nightly 40 % / Offsite 20 %, insurance none 50 % / capped 30 % /
generous 20 %, 15 % Expanding.

| Tool | Play | Paid | Expected per case | Case length | Refused data sells for |
|---|---|---|---|---|---|
| V1 | lock only | 31 % | 3,290 (1.10x) | 10 h | |
| V1 | full heist | 46 % | 7,180 (2.39x) | 20 h, 4.2 rounds | 2,160 (0.72x) |
| V2 | lock only | 40 % | 7,970 (1.14x) | 11 h | |
| V2 | full heist | 64 % | 16,770 (2.40x) | 17 h, 3.6 rounds | 4,280 (0.61x) |
| V3 | lock only | 67 % | 15,770 (1.13x) | 13 h | |
| V3 | full heist | 86 % | 29,670 (2.12x) | 15 h, 3.4 rounds | 6,640 (0.47x) |

"Lock only" takes no data and haggles sensibly. "Full heist" reads the recon files, takes 60 to
100 % of the data, wipes the backups it found, sends proof, threatens when refused and sells to a
rival when the company still will not pay. The test fails if tuning moves lock only outside
0.9x to 1.3x, the full heist outside 1.8x to 2.5x, the full heist's pay rate more than 7 points
from 45 / 60 / 80 %, or a refused case's data outside 0.4x to 1.0x.

Lock-only pay rates match today's tool (30 / 44 / 74 %) within a few points.

## 9. Build order

1. **Rules and tests** (this document, `extortion.*`, `data/c7/extortion.json`, `ri_c7x_tests`).
2. **Data and exfil.** File values and kinds from the industry assets, recon files in the
   generator, the File Copier hook, timed encryption and the backup wipe, the `C7.extort` block.
3. **Ransom Desk and leaks.** The task window, negotiation mails, the three leak outlets, news
   and market shocks.
4. **Responses and money.** IR sweep, feds, marked payments in the C8 ledger, bounty link.
5. **Interplay.** Incident-response contracts, NPC gang world event, the trading watchdog hook
   (needs the stock and options trading work), Script Daemon triggers, achievements, smoke mode
   `ransom`.

## 10. Engine notes (build step 2)

- **Switch.** `RiExtEnabled()` is set in `RiExtOnNewGame`, so only new profiles get the flow.
  Older saves have no `C7.extort` block and keep the lock-and-wait tool unchanged.
- **Files.** On the first admin-capable connect to a company (`RiExtOnPlayerConnect`),
  `RiExtPlaceOn` puts 4 to 7 valuable files (industry asset names, sizes 6 to 20 Gq) and three
  recon files (`Backup_Schedule`, `Insurance_Policy`, `IR_Retainer`) on its Internal Services
  Machine and mainframe. Truth (backups, insurance, retainer) is a hash of salt and company, never
  saved.
- **Exfil.** `RiExtOnFileCopied` (File Copier hook) records recon knowledge and sends a mail.
  A file is "taken" while its title sits in gateway memory. Large transfers can trip the transfer
  alarm: heat, a trace, and that trace runs `alarm_trace_speed` faster.
- **Tool.** The Ransomware bar goes idle, armed, encrypting, locked, wiping, done. Encryption time
  comes from `RiExtEncryptSeconds` and the CPU. Disconnecting mid-run locks what was done so far.
  Backup wipe needs V2+ and backups that exist.
- **Hourly.** `RI_C7_HOURLY` runs open cases (`RiExtHour`), mails the milestones and settles pay
  through `RiC7Pay`. A case nobody touches plays itself with HOLD.
- **Save.** Extension block `C7.extort` v1: enabled, salt, visited and known companies, then the
  rules state from `RiExtSave`.
- **Smoke.** Mode `ransom` (`extort_smoke.cpp`).

## 11. Ransom Desk and leaks (build step 3)

- **Opening it.** Click the Ransomware bar while not on a lockable target and at least one case
  exists. The desk is part of the Ransomware task (`c7tools.cpp`), so closing the tool closes it.
- **Window.** Title with case n/m and the company, `<` `>` to switch case, five status lines
  (`RiExtDeskText`) and one message line. Buttons: Lower, Raise, Proof, Accept, Extend, Walk away,
  Threaten, Publish, Sell to rival. A button is dim while its move is not possible. Accept,
  Walk away, Publish and Sell to rival need a second click within six seconds.
- **Moves** go through `RiExtDeskMove` and take effect at once; the company answers at its next
  round. Proof and Threaten need the stolen files still in gateway memory.
- **Mails.** Every round the company answers in its own voice ("{company} crisis desk"), with a
  different line for a first offer, a rising, flat or falling offer, after proof and after a threat.
- **Leaks** are possible once a case is closed and at least one stolen file is still in memory:
  - *Publish* (desk): market shock `RiExtLeakShock`, news story, corp and feds heat.
  - *Sell to rival* (desk): `RiExtSalePrice(rival)` as dirty money from the company's first market
    rival, a smaller shock that benefits the rival, corp heat.
  - *Exchange*: goods provider `C7.data` lists the data on the Exchange's sell list.
  All three delete the files from memory. Doing any of them to a company that paid costs
  credibility (`cred_betray`).
- **Threat.** Reopens a closed, unpaid case once for `threat_hours`. The second close sends the
  outcome mail but no second news story, fine or failure heat.
- **Clean-up.** A closed case leaves the list when its data is leaked, sold or deleted from memory.

## 12. Responses and money (build step 4)

- **Response team sweep** (`Sweep`, on arrival): a leftover ransom log is traced to the player at
  once (fine, feds +5, corp +15) instead of at the case close, so the player has 6 to 12 hours to
  delete it. The company's white hat backdoors are rolled for discovery (`RiC7AttackNoticed`) and
  `RiImplantSweep` finds an unshipped supply-chain implant of that company or closes the open
  backdoors of a shipped one. A mail says what was found.
- **Feds** are called at open (feds +`heat_feds`, a mail) or when a leak threat makes them join.
- **Marked payments**: a marked payment is added to a marked total (`C7.extort.resp`). While it is
  on the books the feds get +`marked_daily_heat` a day, and the tumbler's lead chance is multiplied
  by `marked_lead_mult` (hook `RiDirtySetLeadBoost` in `dirtymoney.h`). The total shrinks as the
  ledger's exposure does.
- **Public refusal**: a refusing company posts a "we do not negotiate" story and its share price
  edges up; banks and Government use a policy statement.
- **Bounty**: a company that traced the player or was leaked on posts a C1 bounty contract once
  its corp heat reaches `bounty_heat`.
- **Save**: block `C7.extort.resp` v1 (marked total, machines already traced, companies that
  posted a bounty).

## 13. Gangs, incident-response contracts, achievements (build step 5)

- **NPC gangs** (`extortnpc.cpp`, new profiles only): every day after `npc_min_days` there is an
  `npc_daily_chance` per mille chance (at most `npc_max` at once) that one of five invented gangs
  locks the Internal Services Machine of a company that has no case with the player and is off
  cooldown. The system stays down `npc_hours_min..max` hours. The victim pays with
  `npc_paid_chance`, unless the player took its contract. Either way there is a news story and a
  market shock (bad when it pays, a little good when it recovers).
- **Incident-response contract** (`c7_ir`, mission TYPE in the C7 range): posted on the Uplink BBS
  by an NPC victim, and with `ir_own_chance` by the victim of the player's own attack when its
  response team arrives. Pays `ir_fee_base + ir_fee_per_size x size`. Taking it puts the player on
  the response team: an NPC attack ends twice as fast, and the player's own case restores
  `ir_restore` times faster (the price of being paid by one's victim). Mail the employer once
  the system is back up; before that it answers that the system is still locked.
- **Script Daemon**: the daemon remarks on a feds call, a response team, a paid ransom and an NPC
  attack (`RiDaemonSay`, topics `c7x.*`). Rule triggers for the daemon's own scripting are not part
  of this feature.
- **Achievements**: Negotiator, Name and shame, Data broker, Marked money, Fire fighter (`c7.json`).
- **Trading watchdog**: every shock a case causes is a player shock (`ApplyShock` with `byPlayer`:
  the lock, a paid ransom, a published leak, a sale to a rival), so `market/trading_game.cpp` already
  marks puts on the victim and calls and shares in its rivals by how early they were opened, and the
  Financial Conduct Commission reviews the gain (`docs/reimagined/TRADING.md`). Nothing extra is
  needed in the rules; the opening mail warns the player who holds a position in the victim, and the
  `ransom` smoke test checks that a put bought before the lock is marked.
- **Save**: block `C7.extort.npc` v1 (days since the last attack, running attacks), and
  `C7.extort.resp` is now v2 (adds the machines whose restore the player sped up).
