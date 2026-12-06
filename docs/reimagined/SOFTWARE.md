# Software niches (A11)

Dictionary Hacker, Firewall Disable and Proxy Disable used to be dominated by other tools
(a Dictionary Hacker was a cheaper, faster Password Breaker; the Disable tools did what a bypasser
does). Each now has a clear job, and a price.

| Tool | Good at | Costs you |
|---|---|---|
| **Password Breaker** | Quiet and guaranteed. Works on any password. | Slow: time grows with password length and system security. Leaves no log. |
| **Dictionary Hacker** | Fast. Time depends only on where the word sits in a 10,000-word list, so it beats the Breaker on long, well-defended passwords. Versions 2 to 4 are 1.5x, 2x and 3x faster. | **Loud**: starting it leaves a *suspicious* "repeated failed login attempts" log on the target. It fails, with a message, on passwords that are not dictionary words (use a Password Breaker). |
| **Bypassers** | Quiet: no log. Work on one system each. | Need the Connection Analysis HUD upgrade, take a task slot and CPU while running, and end when you disconnect. |
| **Firewall Disable / Proxy Disable** | **Lasting**: disables *every* firewall (or proxy) on the machine, and it stays down until the machine's next maintenance, even if you disconnect and come back. No bypasser to keep running, no HUD upgrade needed. Best for repeat visits and heavily layered targets. | **Loud**: a successful run leaves a *suspicious* "disabled remotely" log. |

"Suspicious" is the game's existing evidence chain (`LOG_SUSPICIOUS`): the company notices the log
after a few hours and starts an investigation that ends in a trace, unless you delete the log first
with a Log Deleter (or the log's owner mission is a Trace User job for that company).

## Where it lives

* Rules and log text: `uplink/src/reimagined/taskmanager/softwarerules.*` (pure, unit tested in
  `tests/reimagined/test_taskmanager.cpp`) and `securitylog.*` (writes the log).
* Tools: `interface/taskmanager/{dictionaryhacker,firewalldisable,proxydisable}.cpp`
  (marked `ReImagined: (A11)`).
* Descriptions and Dictionary Hacker V2 to V4: `uplink/content/data/software/weaksoftware.json`.
  The software shop is rebuilt from data on every load, so existing agents see them.

## Tuning

Speed per version: `RiDictionaryHackerSpeed`. To make a tool quiet again, remove its
`RiLeaveSuspiciousLog` call. No save format changes: the logs are ordinary access logs.

## File_Copier / File_Deleter versions and mission file sizes

Work time = (file size in GigaQuads x base ticks) / tool speed, then the hardware, bounce and line-plan
factors as before. Speed by version (`RiFileToolSpeed`): V1 1.0 (the free starting tool keeps its old pace),
V2 1.5, V3 2.0, V4 3.0. Shop: V2 400, V3 1,200, V4 3,000 credits (both tools).

Single-file steal/destroy contracts get their file size from `RiMissionFileSize`: difficulty 2 (day one) is
always 1 GQ; size grows slowly (1 at d2, 2 at d5, 3 at d8, +0/1 from d3). Only a "large" story (steal: research
files; destroy: crucial mainframe data) from difficulty 4 up doubles it plus 2, so a harder job is not
automatically a bigger file. Bulk jobs (steal/destroy all) are unchanged.

## Software balance (new versions)

Five single-version tools got upgrades, chosen after an audit against pursuit, heat tiers, frames and
case-file scrubbing. Data: `data/software/swbalance.json`; rules: `softwarerules.*`.

| Tool | New | Price | Effect |
|---|---|---|---|
| Password_Breaker | V2 / V3 / V4 | 3,000 / 6,500 / 12,000 | 1.6x / 2.5x / 4x faster (quiet, no log) |
| Trace_Tracker | V5 | 6,000 | V4 readout plus `C<n>` (compromised hops) and `R!` once the target responded |
| Gateway_Scan | V2 | 4,000 | scans twice as fast, warns of a standing frame record |
| Log_Modifier | V3 | 10,000 | edits twice as fast; while owned, a framed fall guy finds out 40% less often |
| Log_UnDeleter | V2 | 9,000 | recovers logs twice as fast |

Smoke mode `swbalance`; Windows scenario `tools\bot\scenarios\swbalance.ps1` (uses the bot `buy` command).
