# Smoke tests and CI (F0-4)

> **TL;DR** `tools/ci/smoke-linux.sh build/linux/bin build/smoke <modes>` runs the real game headless under Xvfb; each mode in the table covers one feature and fails with the stated symptom. Run the modes for what you touched before waiting on CI. *Run locally* has Linux and Windows commands; *Seed sweeps* reproduces world-specific crashes.

Contents: [Run locally](#run-locally) · [CI (.github/workflows/ci.yml)](#ci-githubworkflowsciyml) · [Extending](#extending) · [Seed sweeps](#seed-sweeps)

A fast "did I break it" signal for every branch. Each mode below runs the **real game**
(no mocks), driven from inside the process by `uplink/src/reimagined/smoketest/`:

| Mode | What it does | Fails when |
|---|---|---|
| `menu` | Boots to the login menu, draws a frame, saves `menu.bmp`. | Menu isn't the login screen, the "new user" button is missing, or the frame is blank. |
| `saveload` | `menu`, then: new game (script 90) → registration page of the public access server → register `SmokeTestAgent` through the real registration script (33) → **save** (encrypted `.usr`, `App::SaveGame`) → **log out** to the menu → **load** like the Proceed button (script 91) → compare handle, date, balance, rating and world/computer/people/company/location/mission/message/link counts → let the loaded game run 2 s → plain save A → load → save B → load → save C, require **B == C byte for byte**. | Any step asserts/crashes, any compared value changes, or B ≠ C. |

| `features` | Music & Sound screen (A9/D4) draws; then new game, registration, connect to a bank (A4 records the last route, redial refused while connected, rebuilt on disconnect), save a named route, remember a login (duplicates don't stack), A5 notes (general page, mission page, CRLF/LF paste), A7 Task Manager refuses programs past the tier limit (16 start attempts, 8 run at tier 0), the A3 `game_hardcore` option is latched into the profile, A2 key handlers (typing, UTF-8 backspace, select all, copy, cut, paste), A11 loud tools leave suspicious logs, P7 polish (changelog flow, 1x/2x speed stored, manual and notes search on synthetic data), open Notes, Routes and Save-slot panels (screenshots not blank), C1 gateway defence (`RiDefenseSelfTest`: warning signs before every strike, intrusion, disconnect, restore, flood, repair, counter-hack, backtrace, frame; Gateway Monitor screenshot mid-attack), Batch 2 legibility (`RiLegibilitySelfTest`: digest lines and leak rules, receipts, every radar row state, the Radar screen, `feat-radar.png`), then the real save → log out → load round trip, which must restore routes, logins, notes, the hardcore flag, and the C1 threat, monitor log and heat. | Any step fails or data is lost across save/load. |
| `missions` | D2-c/B6: new game, registration, 6 random contracts per Uplink rating, an investigation contract (log trail exists on the hacked machine, deadline set on acceptance, naming the hacker completes it), a timed contract that runs out (removed, FAILED event), a `takedown` chain whose stage 2 arrives after stage 1, B8 DNS contracts (host-name-only briefing has no address or link; redirect and blackout complete only after the host record is changed); then the real save → log out → load round trip, which must keep the open chain and its stage. | Any step fails or the chain is lost across save/load. |
| `missionsweep` | Every mission kind and both chains, per world: generate, accept, refused before the work, work done in the world, mailed, accepted and paid; later chain stages handed over. Writes `missionsweep.txt` (see `MISSIONS.md`, *Mission sweep*). | Any contract cannot be finished, or a chain loses a stage. |
| `story` | F-COND / F-MAIL / F-BEATS: new game, registration, then a built-in storyline (only present in this mode): a beat sends a mail, gives a story mission and rings the phone; the call is answered and a choice made through the real buttons; the player mails the contact (default reply queued, expected word recognised, attachment completes the mission, payment arrives, the follow-up beat runs); then the real save → log out → load round trip, which must keep flags, beats, the mission state, the known contact and the queued reply. Feature modes like this one register themselves with `RI_REGISTER_SMOKE_MODE`. | Any step fails or story state is lost across save/load. |
| `b3` | B3: plays both shipped storylines in the real game. First the story delay option: 10 days moves the waiting plot scene exactly 10 days (once), lowering it to 5 brings it back, the event queue stays in order, and the applied delay survives save / load. Sinkhole: Wren's call is answered and accepted through the phone buttons (ARC / Arunmor offers become blocked), S1 to S4 complete through mailed files, an edited DNS record, the Switchboard puzzle failed three times and finished the slow way (copied backup file) and the call that turns the inside man; the outbreak hook hands Act 5 to the storyline, the carrier breach puzzle is solved, Revelation fails without a Game Over, the archive is burned (call records wiped) and the ending is recorded. Echoes: E1 to E5 through deleted files, the case archive maze failed three times and the case file fetched from the records annex instead (the unsolved maze is then removed), a Route Tap capture, the forensics puzzle naming the mole (a mailed name alone is refused) and the last-cell breach (failed three times: no fallback, reset after one game hour) plus three deleted core files, then the ending. Waiting times are skipped by running beats directly. Then the real save → log out → load round trip. | A beat, mission, gate or ending does not behave as written, or state is lost across save/load. |
| `ngplus` | B3 New Game+: at the login menu no New Game+ button exists for a profile without an ending; a profile file with two endings is written, the button appears, level 1 is selected (level 2 is not offered yet) and exactly two of five perks can be ticked. The new agent starts at level 1 with seed money and the contact links, corporate systems are harder, HALCYON-7 holds a run log about the previous agent, story pay is 10% up. Reaching an ending writes it to `ngplus.txt` (level 2 and a third perk unlocked) and sends the play-on mail without ending the game. Then the real save → log out → load round trip. | New Game+ is offered wrongly, a perk or the overlay is missing, or the level is lost across save/load. |

| `puzzles` | C5 one-off puzzle hacks: new game and registration, then the Darwin memory dump is placed by the real classic-mission rule (Darwin mission in the list + connect to the Darwin LAN; placing twice is a no-op), two failures send the hint mail, Dump_Analyser V2 is run and must mark the dump (`puzzle-memdump-analyser.bmp`), and the maze, switchboard, forensics and a three-node breach are placed on internal services machines. Each is opened (`puzzle-<kind>.bmp`), solved by its test solver, and must restore the file server it gated (the maze also copies its goal file to the gateway). Then the real save → log out → load round trip, which must keep the solved flags, failure count and classic-story flag. | A puzzle is not placed, does not open, the solver fails, the gate is not restored, or state is lost across save/load. |
| `difficulty` | C6-a: the Difficulty button on the login screen cycles Agent, Veteran, Elite, Custom (the knob list opens, a knob moves, Reset and Done work, the list wraps). The new agent is made on Elite: knobs, achievement counters, hop time on a real system is about 1/1.5 of the Agent table. Lowering goes to Veteran only and survives the real save / log out / load round trip, with the lowered flag. | The button is missing, a table is not latched or restored, or the hop-time ratio is off. |
| `pentest` | PENTEST: a real pentest contract is posted and accepted (audit window opens), the player connects, gets past a firewall and cracks the admin password (two findings), a completed trace and a suspicious log inside the window are waived (no heat, disconnect only), the Audit report opens from the toolbar, the password is switched to Withhold and the report is submitted; the employer pays fee + bounty, the firewall is patched, and after a password change the withheld finding still gets the player in. After the real save / log out / load round trip a forced discovery brings heat, the ban, and a banned company posts no pentest. | Any step fails, the pay is off, or the audit is lost across save/load. |
| `manual` | C6-b: the Manual screen opens from its screen id, lists software, a topic is read and Back returns, the category cycles, a topic opens by id (as the shop's Manual button does) and an unknown id falls back to the list. Screenshot of a reading page. | The manual does not open, a list is empty, or a topic shows no text. |
| `tutorial` | C6-b: the question (Yes / Later / Classic) appears for a new agent; Yes starts the first chapter; a scripted player opens the screens, adds a note and skips the rest, and both shipped chapters finish through the real conditions (screenshot shows the panel and the pulsing border). Counters are written and the progress survives the real save / log out / load round trip. | The question is missing, a step never completes, or progress is lost. |
| `opening` | C6 opening day on Agent: choose Thief on the real login screen; accept the opening BBS offer, make the two-relay practice connection, copy the training file, perform a real bank transfer, take the real-company file and record an upgrade. Both the chain and background survive save/load. `ri_story_tests` separately checks an exact mid-chain story-state round trip. | A gate, target, action, payment or saved background/chain state is wrong. |
| `endgame` | E5: Hall of Agents on the login screen (lists an archived agent, opens and closes), a pending legacy (Nest egg) and New Game+ level 1 with the Burned variant; the agent starts on Agent with Burned's knobs, feds heat 40 and +1,500c; the opening chain runs end to end; rating 320 sends three title mails once, the Raise button and the Standing panel appear (`endgame-standing.png`), the raise goes to Veteran with Burned on top and only once; rating 2600 is #1 with Daemon remarks; Agent Status has Retire this agent (`endgame-status.png`); the archive writes the Hall entry and a new legacy; save/load keeps everything and announces nothing again. | A login control, overlay, title, raise, rank or archive is wrong, or state is lost across save/load. |
| `endgame_nameless` | E5 Nameless variant: New Game+ level 1 with the seed money perk ticked and Nameless chosen; the agent starts with 0c, no perk money and the archived agent's rating (650) without re-announced titles, the raise is available; the opening chain runs end to end from 0c; save/load keeps the variant and rating. | Money, perks or the kept rating are wrong, or the opening chain cannot finish. |
| `cheats` | Cheat menu: off by default, F1 opens it when enabled, every action runs, the agent is flagged and the flag survives save and load. | The menu is on by default, an action does nothing, the flag is lost. |
| `ui` | A8 window behaviour through the real mouse handlers: seven Task Manager tools are started; for each, a drag from every part of its window must move all of its buttons by the same amount without changing the task count, its corner grip must resize it (every button stays inside the new size, also while the tool updates itself, and a drag back restores it), a plain click must move nothing, and its Close button must close it and remove its buttons. The status panel is dragged, rebuilt at the same place, resized by its corner grip (the background follows, every button stays inside, a rebuild keeps the size) and stopped at its smallest size; InterNIC's link list made shorter by its grip is rebuilt with 4 rows fewer at 15 px spacing, keeps them when opened again, and Reset windows brings them back. With a reserved top strip (a menu bar) the remote screen moves below it at once, is built below it, and a drag stops at it. Ops > Edit layout shows the layout bar, a click selects the status panel, arrow keys nudge it by single pixels, and preset 1 brings the nudged layout back after a reset. The Market Monitor lays itself out in its box: a company's page is opened, the window is shrunk by its grip to its smallest size (every part inside the background, every row above the status line, the long page shows v and scrolls), dragged into the top-left corner and grown by its grip to fill the screen (more rows, all inside), keeps that size when opened again, and leaves no background behind when closed. A moved status panel gets a button its screen makes or builds again later where the panel is now. The pointer shapes over the Market Monitor: move on the title, resize arrows on the left and bottom edges and the grip, a hand on a button; hovering the title sets the system pointer. Then the real save → log out → load round trip. | A window moves partly, a drag or click starts or stops a task, Close leaves buttons behind. |
| `zephyr` | ZephyrOS shell (ZEPHYR.md) through the real mouse handlers: the classic toolbar, date bar and mini map must be hidden, the dock at the bottom and the top strip reserved for the menu bar; hovers the Monitor dock tile (`zephyr-dock`) and clicks it (the hardware screen must open); opens the ZephyrOS menu (`zephyr-menu`), Utilities (`zephyr-utilities`) and the Mail dock menu (`zephyr-dockmenu`), picks New message... (send mail must open); picks About (`zephyr-about`) and closes it; pauses and resumes from the menu bar speed control; turns the shell off (`zephyr-classic`; the strip must be released). Then the real save → log out → load round trip. | Classic HUD still showing under the shell, a dock not at the bottom, a wrong hover, a tile, menu, menu row, close control or speed segment that does nothing, shell buttons left or the classic HUD missing after turning it off. |

| `botplay` | Player-bot (`BOT.md`): the shop lists Password_Breaker and buying it shows in the ledger as exactly 1,500 spent on software; the shortcut `job auto 1` pays and the ledger lists the job, the earning and the hacked company; then real play (`play start`, one `play step` a second): the bot builds the bounce route, cracks the login with the real Password_Breaker and carries on through the screens until the attempt ends in some outcome (paid, traced, bailed or failed, for example blocked by a Security v2 screen). The outcome is not asserted, because the live trace may win; the exact result is in the log. Then the real save / log out / load round trip. | The shop, ledger or shortcut disagree, real play never starts or never ends an attempt in 240 steps, or the game crashes while a tool runs. |

| `timetrial` | Time trial (`TIMETRIAL.md`) with the real-play bot as the player: `timetrial setup who=bot` takes the day-one job, routes and connects; the pinned briefing is on screen; `play step` plays it while the recorder runs; the run ends with an outcome (copied, traced or disconnected, which one is not asserted), a trace start whenever cracking started, timestamps in order and the result file written. Then the save / load round trip. | Setup never arms, the briefing or clock is missing, the run does not end in 300 steps, or timestamps are out of order. |
| `underground` | C8: dirty money (receipt heat 20,000 -> +5, daily +2 at 60,000, the balance clamp), the real Crypto_Tumbler (fee, batch, auto mode, `tumbler.png`), user DB placement and credential stuffing (a win leaves nothing, a failure leaves a suspicious log and a lockout, `credstuffer.png`), the Exchange installed on Uplink Internal Services (`exchange.png`), buying a zero-day and a user DB, selling a user DB (dirty, corp heat) and provider goods, a firewall zero-day bypassing a real firewall until disconnect; then the real save -> log out -> load round trip, which must keep the ledger, the auto flag and the lockout. | A step fails or C8 state is lost across save/load. |
| `ransom` | C7 extortion on a new profile: valuable files and the backup schedule are placed on first admin connect, copying the schedule teaches the backups (recon mail, case file), copying two valuable files raises leverage and the estimate, the Ransomware bar arms, encrypts over time, locks and wipes backups, the hourly tick runs the case to a close; the Ransom Desk opens from the bar (`ransom-desk.png`), the Exchange lists the stolen data, a threat reopens an unpaid case once, and the data is sold to a rival (or published after a paid case, which costs credibility) only on the second click; a second, forced case with the feds and a response team checks the sweep (the log is traced, a fine follows), a put bought on the victim before the lock is marked for the regulator, the feds heat, and that a marked payment adds daily feds heat and survives the save; an NPC gang attack that locks a system, posts an incident-response contract, ends sooner once the player takes it and pays the fee on a completion mail, and a second attack left running through the save; then save -> log out -> load must keep knowledge, credibility and settled cases. | A step fails or `C7.extort` state is lost across save/load. |
| `economy` | Batch 4 (`ECONOMY.md`) on a new profile: the standard line is free; moving to fibre + 1 uplink sets the weekly cost and speeds up a remote copy, softens a flood, lowers latency and widens the reroute window; the weekly bill mail is posted, an unpaid bill drops the uplink first, a paid bill is taken at the due date; the fixer reaches his third tier at rating 9, introduces himself, and his offer becomes a job in the player's list (not on the BBS) that pays when completed; a stake front and a shell are made (regulator risk goes up), the weekly settlement runs and 30,000 is laundered through the shell; the Glasshouse chain posts stage 1 on the BBS and stage 2 arrives after it; the Accounts screen self-test; then save -> log out -> load must keep all four `ECON.*` blocks, after which Glasshouse is played to `glasshouse:rival`. | A step fails or `ECON.*` state is lost across save/load. |

| `uitour` | UI QA (`UIQA.md`): visits the login menu screens, registration (every background choice), the tutorial question (also while the Gateway window is rebuilt), a message box, every dock app, every local screen and one server screen of each kind; geometry rules after each view, screenshot `tour-<view>.png`, `uiqa-findings.txt`. `SMOKE_SCREEN=WxH [SMOKE_PLAYER=1]` picks the size. | A severity 1-2 finding not in `tests/reimagined/uiqa/known.txt` (a clickable control buried, under the dock or off screen). |
| `uiinteract` | UI QA: drags every local and sample server window to the four corners and resizes it to smallest and largest with the real mouse handlers; dock hover per tile; same rules. | A new severity 1-2 finding (window did not move, left the screen, left parts behind, children outside after a resize, dock tile with no hover). |

| `servers` | Like `saveload` up to registration, then connects straight to each computer named in `UPLINK_SMOKE_SERVERS` and shows the listed screens, e.g. `UPLINK_SMOKE_SERVERS="Halcyon Archives Vault:0,2,5\|Other server:0"`. Writes `server<N>-screen<M>.bmp`. For checking data-defined servers (D2-b/B1); not run in CI by default. | A named computer or screen does not exist, or a frame is blank. |

| `savefixtures` | Batch 6: every registered save-extension block has a golden fixture for every version it has shipped (`tests/reimagined/fixtures/saveblocks/`), each loads clean through the real chunk reader, the loader consumes the whole payload, and save -> load -> save gives the same bytes. Then a truncated and a garbage `<handle>.tmp` are planted beside a real `App::SaveGame` save: the live `.usr` must not change and the next save replaces them; after the real save / log out / load round trip a garbage `.tmp` is planted and the agent logs in again from the `.usr`. | A block version has no fixture (bumping a version fails here), a fixture does not load or round-trip, or a leftover `.tmp` changes or replaces the save. See `SAVES.md`. |
| `demo` | Batch 6: plays the demo scripts named in `RI_DEMO` (default all): `trade`, `portfolio`, `market`, `gateway`. Screenshots go to `<out>/<script>-<shot>.png` (`build/smoke/demo/`). See *Demo mode* below. | A script is unknown, a step fails, or a screenshot is blank. |
| `coverup` | Cover-ups (`COVERUP.md`): feds tier 2 puts the case file on the police records server (link, informant mail); deleting it halves the floor clock once and leaves the heat alone; tier 5 needs all three copies gone; a trace on a holder costs a tier. A conviction on another agent names the fall guy and reveals their gateway; two systems with logs rewritten to that address move 22 feds heat through the floor (tier 4 to 2) and cool their companies; discovery brings half back and the agent's heat to 60; a second fall guy is refused during the cooldown; a trace on a forged system returns everything and jumps the feds to tier 4. Then the real save -> log out -> load round trip with a planted fall guy and an open case, which is scrubbed after loading. | A step fails or `HEAT.cover` state is lost across save/load. |
| `worldecon` | Living economy (`WORLDECON.md`): accounts and budgets exist for the listed companies, a share trade's broker fee is counted and reaches treasuries, three game days run, payouts are authorised or refused by treasury (ransom, buy-back, contract), a cash crunch makes news, the bot commands `econ` and `stock` answer, then save / log out / load keeps totals and accounts. | A budget or treasury is missing, a flow is not counted, a broke company pays, no news, a command fails, or state is lost on load. |
| `rivalgoals` | Rival goals (`RIVALGOALS.md`): a forced raid drains the victim's treasury, pays the rival, plants a log and leaves a trace; a player hit becomes a hunt, one rival shadows it and another frames the player with a forged log (corp heat); deleting the log gives the heat back; a trace is followed to the rival's gateway; contract-chasing goals raise the claim bias; 40 days run with rivals setting and finishing goals alone; save / log out / load keeps goals, hunts and traces. | No goal finishes, the treasury does not pay, no trace or log, a frame is not scrubbed, the bot command fails, or state is lost on load. |
| `rivalsui` | Rivals screen (`RIVALGOALS.md`, "Rivals screen"), with the ZephyrOS shell on: forced trails (a clear one, a lead, a cold frame, one already followed; the rest made cold); opens from the Missions dock menu below the menu bar; the screen view names the right rivals and goals; Follow on a clear trail puts the gateway in the links and the button goes; a cold trail has none; Locate puts the frame's server in the links; scrubbing shows on the frame row; the close control closes it; after save / load the followed trail is still followed. Screenshots `rivals-trails` (key screen), `rivals-after`. | The window does not open from the dock menu, sits under the menu bar, shows the wrong knowledge, a button is missing or does nothing, or state is lost on load. |
| `gatewaylinks` | Gateway link list: rows left behind by an earlier list are cleared, links handed out (as a finished mission does) get their own aligned rows, also after the window was dragged and resized (`gateway-links-added`). |
| `startscreen` | City bonus box on the gateway map (pointing at a city shows its bonus and perk, `gateway-perks`), glass connecting animation and Gateway link list: the start nodes (your PC, key, lock, public access server) are built at their final places and drawn by the glass callbacks (`start-connecting`), removed again; the Gateway link list opens with its glass window behind it (`gateway-links`). Then, on that fresh agent, the Gateway window is dragged by the empty margin of its glass frame (no edit mode): every button moves by exactly the drag; its title shows the move pointer; dragged past the top-left and the bottom-right corner it moves as one and stops wholly on screen, below the menu bar. Inert on a classic theme. | A node or the link panel is missing, or the nodes are left behind; the Gateway window cannot be picked up by its frame, moves partly, or goes off screen. |
| `disconnect` | Menu bar Disconnect button: connected, the red button shows (`disconnect-bar`); clicking it through the real mouse handler ends the connection and the button goes; after reconnecting Ctrl+D does the same; offline there is no button and the call does nothing. | The button is missing, a click or Ctrl+D leaves the connection up. |
| `playtest` | Balance playtest (`BALANCE.md`): new game and registration, then the **whole world** runs in 10-minute steps (scheduler, every feature notification, NPC agents, rivals, C1, C7, economy, digest) for `RI_PLAYTEST_MONTHS` (default 2) with a scripted player of profile `RI_PLAYTEST_PROFILE` (`quiet`, `normal` default, `aggressive`) who finishes contracts, trades, hacks, pays fines, launders and answers threats. Writes `playtest.log` (money, rating, heat, threats and every mail by sender, per month). Then the real save -> log out -> load round trip. | The agent's game ends, no contract was ever found, the agent ends in debt, mail averages more than `RI_PLAYTEST_MAX_MAILS` (6) a day, or state is lost across save/load. |

Screenshots: `menu.bmp`, `registration.bmp`, `loaded.bmp` (CI converts them to PNG on Linux).
Every line the harness prints starts with `[smoketest]` and goes to `debug.log`
(the game redirects stdout/stderr there). Exit code: 0 pass, 1 failed check,
2 watchdog timeout.

Why B == C and not A == B: `Load()` rebuilds a few fields instead of restoring
them (today exactly one: `RemoteInterface::previousscreenindex`, reset by
`Create()`), so A vs B is only logged. A field that is saved but not loaded (or
the reverse) misaligns the stream and fails the test.

## Run locally

Linux (needs `xvfb-run`; ImageMagick optional):

```bash
cmake --preset linux && cmake --build --preset linux
tools/ci/smoke-linux.sh                       # both modes, output in build/smoke/
tools/ci/smoke-linux.sh build/linux/bin build/smoke saveload
tools/ci/smoke-linux.sh build/linux/bin build/smoke pacing     # market and economy pacing report, see MARKET.md and ECONOMY.md
RI_PLAYTEST_PROFILE=aggressive RI_PLAYTEST_MONTHS=6 SMOKE_TIMEOUT_SEC=600 tools/ci/smoke-linux.sh build/linux/bin build/smoke playtest   # whole-game balance run, see BALANCE.md
```

It uses a throwaway `HOME`, so your own `~/.uplink` profile is never touched.

Windows (Developer PowerShell, after `cmake --build --preset windows-release`):

```powershell
pwsh tools\ci\smoke-windows.ps1               # output in build\smoke\
```

The script removes `debug.log` and the `SmokeTestAgent` save from the game's user folder (`%APPDATA%\UplinkReImagined`, or `users\` next to the exe in portable mode). Or by hand:
`uplink.exe -graphics_fullscreen --smoketest=saveload --smoketest-out=C:\temp\smoke`.

## CI (`.github/workflows/ci.yml`)

| Job | Runner | Blocking | Notes |
|---|---|---|---|
| Linux build + smoke tests | ubuntu-24.04 | yes | apt packages, ccache cached; every smoke mode (including `savefixtures` and `demo`) under Xvfb (Mesa llvmpipe). |
| Windows build | windows-2022 | yes | MSVC x64 via the `windows-x64` preset, the runner's vcpkg, vcpkg binaries cached with `actions/cache` (files provider). |
| Windows smoke tests | same job | yes | Hosted runners only have GDI OpenGL 1.1; blocking. Runs `menu saveload features ui missions story opening economy ransom savefixtures` (see the script's `-Modes`); pass `-Modes` for others. |
| Linux ASan/UBSan smoke tests | ubuntu-24.04 | yes | `linux-asan` preset (AddressSanitizer, UBSan without vptr, libstdc++ debug containers/iterators), every smoke mode, first error aborts. Catches bugs that only crash on some machines, like a notepad pointer bug. Run locally: `cmake --preset linux-asan && cmake --build --preset linux-asan`, then `ASAN_OPTIONS=detect_leaks=0 tools/ci/smoke-linux.sh build/linux-asan/bin build/smoke-asan` (about 10 times slower to build, a few minutes to run). |

Minute budget (private repo; Windows minutes count double): runs on pushes to
`main`, on PRs and by hand only; a new push cancels the older run; doc-only
changes skip CI. Expect the first Windows run to take 20 to 30 minutes while
vcpkg builds SDL2, SDL2_mixer, FreeType, FTGL, libtiff and libmikmod; later runs
reuse the cached binaries. Linux takes a few minutes. Artifacts (screenshots,
logs, the plain round-trip saves) expire after 7 days and are private to the repo.

## Extending

Add a step function in `smoketest.cpp` and chain it with `GciTimerFunc` so real
frames run in between. A feature that adds saved data (via the F0-3 extension
chunk) should add its own value to `WorldFacts` so the round trip checks it.

## Demo mode (marketing captures and regression screenshots)

`RI_DEMO=<script>[,<script>...]` with the `demo` mode plays named demo scripts: small data-driven lists of
`{ screen, page, seconds, shot }` steps. Each step opens the local screen through the real interface
(`LocalInterface::RunScreen`, like the toolbar), lets the script pick a page inside it, waits, and saves
`<script>-<shot>.png` into the output folder. No `RI_DEMO`, or `RI_DEMO=all`, plays every script. It runs headless under
Xvfb like every other mode and finishes with the real save / log out / load round trip.

```bash
tools/ci/smoke-linux.sh build/linux/bin build/smoke demo                         # all scripts -> build/smoke/demo/*.png
RI_DEMO=trade,portfolio tools/ci/smoke-linux.sh build/linux/bin build/smoke demo
```

| Script | Where it lives | Shots |
|---|---|---|
| `trade` | `market/market_demo.cpp` | `trade-ticket` (trade page with the option ticket) |
| `portfolio` | `market/market_demo.cpp` | `portfolio-portfolio`, `portfolio-position` (the demo first buys shares and two options) |
| `market` | `market/market_demo.cpp` | `market-overview`, `market-list`, `market-detail` |
| `gateway` | `hardware/hw_demo.cpp` | `gateway-hardware`, `gateway-memory`, `gateway-status` |
| `hud` | `core/hud_demo.cpp` | `hud-toolbar`, `hud-ops-menu`, `hud-ops-radar` (the toolbar and its Ops menu; `RI_HUD_DEMO_CLASSIC=1` captures the Classic theme) |
| `layout` | `ui/layout_demo.cpp` | `layout-status`, `layout-hardware`, `layout-memory`, `layout-finance` (each panel widened by its corner grip), `layout-status-small` (shrunk to its smallest size), `layout-edit` (the layout edit bar with the status panel selected) |
| `layout-remote` | `ui/layout_demo.cpp` | `layout-remote-links`, then `-links-grow`, `-bbs-grow`, `-files-grow`, `-logs-grow`: remote screens made taller by their corner grip show more rows |
| `layout-tools` | `ui/layout_demo.cpp` | `layout-tools-tools`: File Copier widened by its corner grip next to an unchanged File Deleter |
| `swbalance` | Software balance: the shop lists Password_Breaker V2-V4, Trace_Tracker V5, Gateway_Scan V2, Log_Modifier V3 and Log_UnDeleter V2 at the agreed prices, the version speeds match `SOFTWARE.md`, and an owned Log_Modifier V3 lowers frame discovery. | A version or price is missing or a speed is wrong. |

`RI_TRADE_DEMO` (market monitor self-test) still works but is superseded by `trade` / `portfolio` here.

**Adding a script for your feature** (one new file, no edit to the harness; `smoketest/demo.h` has the full comment):

```cpp
#include "reimagined/smoketest/demo.h"

static const RiDemoStep kSteps [] = {
    { SCREEN_RI_MYFEATURE, "detail", 1, "detail" },     // screen id, page text for showPage, seconds, shot name
};
static bool Show ( int screen, const char *page, std::string &error ) { return MyFeatureShowPage ( page, error ); }
static const RiDemoScript kScript = { "myfeature", "what it shows", NULL /* prepare */, Show, kSteps, 1 };
RI_REGISTER_DEMO ( kScript );
```

`prepare` (optional) runs once before the first step: give the agent money, files or state. `showPage` (optional) runs after
the screen opened: expose a small function from your screen's `.cpp` that selects a page (see
`RiMarketMonitorDemoPage`). Names are lower case letters, digits, `-` and `_`.

## Scripted playtests on Windows (one command)

`tools\playtest.bat` is the whole loop on a Windows PC: it fetches the latest main build into the play folder
(`tools\update\update.ps1`), plays a suite of the smoke modes above in the real `uplink.exe` (new agent, tutorial and
opening, missions, trading and market demos, ransomware desk, hardware buy, economy, save / log out / load), then
writes `report.html`, `report.md` and `results.json` with every screenshot as PNG into
`<play folder>\playtest-results\<timestamp>\`, and opens the report. Each mode gets its own throwaway profile
(`UPLINK_USER_DIR`), so your own saves in `%APPDATA%\UplinkReImagined` are never touched. A mode fails on a non-zero exit
code; it is flagged WARN if its `debug.log` holds `CHECK FAILED`, an assert, an exception or an ERROR line. Exit code 0
means everything passed.

```
tools\playtest.bat                           # standard suite
tools\playtest.bat -Suite quick              # menu, saveload, tutorial, opening
tools\playtest.bat -Suite full               # every mode
tools\playtest.bat -Modes demo,ransom -Demo trade,portfolio -SkipUpdate
tools\playtest.bat -Seed 101                 # reproduce a world
```

New play sessions are added as smoke modes or demo scripts (see *Extending* and *Demo mode*); put the mode name in a
suite in `tools/playtest/playtest.ps1` to include it.

## Seed sweeps

`UPLINK_SEED=<n>` (smoke harness only) seeds the random number generator just before the
new game is generated, so a world that crashes can be reproduced. Example sweep:

```bash
for s in $(seq 1 50); do UPLINK_SEED=$s tools/ci/smoke-linux.sh build/linux/bin build/smoke-$s story b3 puzzles; done
```

CI runs seeds 101, 202 and 303 on `saveload missions story b3 puzzles features pentest`, plus a
12-month `pacing` run with seed 404. A sweep of seeds 1 to 70 over all modes found no
failures when this was added.
