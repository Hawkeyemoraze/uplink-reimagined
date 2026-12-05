# Work order

Plan that replaces the brief's suggested order (D1+D2 first would sit on every other feature's files).
Principles: defuse hotspots first (`ARCHITECTURE.md` §7), one owner per hot file at a time
(`../OWNERSHIP.md`), build data-driven systems when the first feature needs them.
IDs like F0-x are plumbing tasks that aren't in the brief. Specs for C1, B3, C5, C6 and shared
frameworks: [`design/`](design/README.md).

## Waves

| Wave | Tasks | Owns / notes |
|---|---|---|
| **0 Foundation** | F0-1 first Windows build; F0-2 platform hygiene (`%APPDATA%` data, windowed default); F0-3 extension chunk, reserved ids, registries; F0-4 smoke harness + CI; D1-core `UT()` mechanism | F0-1 first, then the rest in parallel |
| **1 Platform** (4 tracks) | T1 UI: A1 scaling, A2 copy/paste, A8 window behaviour, A6 legibility (in that order). T2 persistence: A3 slots + Hardcore, A4 routes/passwords, A5 notes. T3 audio: D4 + A9. T4 data: D2-a `mods/` folder, software/hardware/gateway tables | T1: `lib/gucci`, `lib/eclipse`, `app/opengl*`. T2: `app.cpp`, `mainmenu/login*`, `connection.cpp`, `agent.cpp`. T3: `lib/soundgarden`. T4: `data.*`, `bungle`, `redshirt` |
| **2 Tools and content** | A7 task manager v2 then A11; D2-b servers from data then B1 server types then B8 DNS; B2 security v2; A12 map + D3 texture; D1-bulk part 1 | A7: `lib/vanbakel`, `taskmanager.cpp`. D2-b/B1: `worldgenerator.cpp`, `langenerator.cpp`. B8 then owns `missiongenerator.cpp` |
| **3 Mechanics** | D2-c mission registry then B6 twists; B4 events then B5 reactive world; C3 fiction toolset; C3-AI Script Daemon; then C1 defence (needs B4/B5 and C3) | `missiongenerator.cpp`, `world/scheduler/*`, `newsgenerator.cpp`, `consequencegenerator.cpp`, `reimagined/daemon/` |
| **4 Story** | B3 story + NG+; C5 puzzle hacks; B7 easter eggs; D1-bulk part 2 | `plotgenerator.cpp`, `scriptlibrary.cpp` (B3) |
| **5 Polish** | C6 difficulty + tutorial; A10 achievements + stats; final D1 sweep, mod example, full playthrough | Needs the final feature set |

Key dependencies: A1 before A12 and D1-bulk-1; D2-a before A7 and D2-b; F0-3 before B2 and B4; A4/A5/A7
before C3-AI; B4/B5/C3 before C1; B8 before D2-c/B6.

## Working agreements

1. One branch per feature, small PRs into `main` of the **private** repo; rebase often.
2. Check no open branch owns a hot file before editing it.
3. New saved data goes in the extension chunk, new ids in your reserved range, new strings through
   `UT()`, new content in data files where the D2 loader exists.
4. Keep the era look (monospace/retro styling, original palette and sounds).
5. CI green (Windows + Linux build, smoke boot, save/load) before merge.
6. Mark original-file edits with `ReImagined:`; keep CRLF files CRLF.
