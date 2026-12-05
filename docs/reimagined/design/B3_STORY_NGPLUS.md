# B3: Story extension, second exclusive storyline, post-game and New Game+

> **TL;DR** Design spec for B3: Act 7 "Echoes", the exclusive "Sinkhole" storyline, and post-game / New Game+. Owner of `plotgenerator.cpp` in Wave 4. For the built result read `../STORY.md` sections 4-5.

Contents: [1. Where the vanilla story stands (for reference)](#1-where-the-vanilla-story-stands-for-reference) · [2. Act 7 "Echoes" (Arunmor ending, and neutral players who survive Act 5)](#2-act-7-echoes-arunmor-ending-and-neutral-players-who-survive-act-5) · [3. "Sinkhole": the second storyline (exclusive with ARC and Arunmor)](#3-sinkhole-the-second-storyline-exclusive-with-arc-and-arunmor) · [4. Post-game and New Game+](#4-post-game-and-new-game) · [5. Code plan](#5-code-plan) · [6. Dependencies on other threads](#6-dependencies-on-other-threads) · [7. Test plan](#7-test-plan)

Three deliverables, one owner of `plotgenerator.cpp` (Wave 4, W4-1):

1. **"Echoes"**: a new Act 7 after the Arunmor victory, five missions that tie off Andromeda.
2. **"Sinkhole"**: a second storyline, mutually exclusive with ARC and Arunmor, built on the new
   telecom, DNS and hidden-system content (B1, B8, B7, C3).
3. **Post-game and New Game+**: play on after an ending, and start a new agent who carries a
   little forward into a harder, slightly different world.

Slot: `RI_SLOT_B3` (15). Folders: `uplink/src/reimagined/story/` (F-BEATS engine, see
FRAMEWORKS.md) and `uplink/src/reimagined/ngplus/`. Story content: `uplink/content/data/story/`.
Doc on landing: `docs/reimagined/STORY.md`.

All new story content is **data** (`data/story/*.json`) run by F-BEATS. `plotgenerator.cpp` gets
only the small gates listed in section 5. All story text in this spec is original.

---

## 1. Where the vanilla story stands (for reference)

* `PlotGenerator::Run_Scene ( act, scene )` (`world/generator/plotgenerator.cpp:399`) switches on
  acts 1 to 6. Scenes are scheduled with `RunPlotSceneEvent`.
* `playerloyalty`: 0 none, -1 ARC, 1 Arunmor. ARC's offer is Act 2 Scene 1 (`:1615`, "Maiden
  Flight"); Arunmor's approach is Act 2 Scene 3 (`:1805`).
* Endings: `Run_Act5Scene6` (`:2884`) ends the game for ARC loyalists when ARC is busted;
  `Run_Act5Scene7` (`:2925`) is the uncontrolled Revelation release: Grand Tour award,
  `game->WinCode`, `game->GameOver`. Act 6 is the Arunmor victory ("This is the end of the plot"),
  after which the game simply continues.
* Special Awards are bits 0 to 11 of `specialmissionscompleted`; A10 already turns them into
  achievements. **New storylines do not add bits**; they use stats and `data/achievements/b3.json`.

## 2. Act 7 "Echoes" (Arunmor ending, and neutral players who survive Act 5)

Starts 3 game days after Act 6's last scene for Arunmor loyalists, or 3 days after
`revelation_releasefailed` for players with no loyalty. Contact: the Arunmor security chief
(cast role `arunmor_chief`, a generated person, mails from `internal@Arunmor.net` like vanilla).

| # | Mission | Uses | Completion (F-COND) | Pay |
|---|---|---|---|---|
| E1 | **Residue**: three systems from the vanilla `PlotGenerator::infected` list still hold dormant Revelation copies. Delete them. | vanilla file servers | `not file_on` for all three (titles `Revelation`, chosen at beat start from `infected`; if fewer than three exist, the beat creates them on random corporate file servers) | 12,000 |
| E2 | **Ledger**: find where Andromeda's money went. Track ARC's former finance director (`arc_cfo`) with Device Tracker, then find their case file in the IBI Case Files Database and mail it to the chief. | C3 Device Tracker, B1 IBI | reply expectation: attachment title `IBI case {cast:arc_cfo}` | 18,000 |
| E3 | **Leak**: someone is selling Faith's source. A broker is active on the Night Owl Exchange; tap a bounce on their route to catch the sale. **Choice**: hand the captured buyer list to Arunmor (`flag b3.echoes.loyal`) or keep it and sell it to an unknown buyer for more (`b3.echoes.sold`, Arunmor heat +40, opens a C1 threat from `faction:arunmor`). | B7 Night Owl, C3 Route Tap | tap capture mail containing `FAITH-SRC` (the beat registers a capture template with C3's tap engine through a small `RiTapAddCapture` hook) | 20,000 or 35,000 |
| E4 | **Inquiry**: federal agents want to know who leaked ARC's research back in Act 1. A C5 *Log Forensics* puzzle on the IBI server: reconstruct the timeline and name the mole (the vanilla `act1scene3agent` or `act1scene4agent`, decided at beat start). Naming the right person clears fed heat; naming a rival agent instead frames them (`agent:` heat to 0, stat `b3.framed_rival`). | C5, B1 | puzzle solved flag | 15,000 |
| E5 | **Last Cell**: the last Andromeda cell runs from three servers that must be opened inside one 90-second window. C5 *Coordinated Breach*. | C5, server templates `story/andromeda_cell_*.json` | puzzle solved flag | 40,000 + ending `echoes` |

The ending sends an epilogue mail whose text depends on flags (`echoes.loyal`/`sold`,
`framed_rival`), adds stat `b3.ending.echoes`, records the ending for NG+ and **does not end the
game** (post-game, section 4).

## 3. "Sinkhole": the second storyline (exclusive with ARC and Arunmor)

### Premise
Engineers inside **Meridian Telecom** (B1's telecom company) call themselves **the Lattice**.
They have found that Meridian's lawful-intercept division sells subscriber call records (the data
Device Tracker reads) and has quietly given ARC access to the telephone backbone that Revelation
will spread over. The Lattice will not side with either corporation; they want to *sinkhole* the
outbreak at the network level, using DNS and switching instead of Faith.

Contact: **Wren** (F-MAIL contact `lattice.wren`, `wren@lattice.net`). Antagonist: the intercept
division's director (cast `intercept_director`, generated person).

### Exclusivity
* **Offer**: beat `invite` fires 1 game day after vanilla Act 1 Scene 8 (Uplink's warning to all
  agents) when `loyalty none` and Uplink rating at least *Experienced*. In NG+ it fires for any
  rating.
* **Accepting** (phone call with Wren, choice "I'm in") sets `b3.branch = lattice`. From then:
  ARC's Maiden Flight offer and Arunmor's approach are **not sent to the player** (gates in
  Act 2 Scene 1 and Scene 3). The vanilla plot still runs between NPCs exactly as it does for a
  player who ignores it.
* If the player has already taken ARC's or Arunmor's side, `invite` never fires. Declining Wren
  closes the storyline for that agent.
* The vanilla Special Awards for ARC/Arunmor missions are therefore unreachable on a Lattice run;
  NG+ makes a second run cheap (section 4).

### Missions
| # | Mission | Uses | Completion | Pay |
|---|---|---|---|---|
| S1 | **Dial Tone**: break into Meridian Telecom Call Records, copy the intercept division's export log, mail it to Wren. | B1 telecom | reply expectation: attachment `Intercept export log` | 10,000 |
| S2 | **Wrong Number**: the division exfiltrates records to a host name. Edit its entry in DNS Root Server B so it resolves to the Lattice's sinkhole instead. | B8 DNS root records | `record` server `DNS Root Server B`, name `<exfil host>`, field `Address` equals the sinkhole IP | 14,000 |
| S3 | **Switchboard**: a new server, *Meridian Switching Centre* (created lazily from `story/meridian_switching.json`), patches calls between regions. C5 *Switchboard* puzzle: reroute the intercept trunks into the sinkhole. | C5 | puzzle solved | 18,000 |
| S4 | **Night Owl**: the division's inside man meets contacts through the Night Owl Exchange. Find who he is (board posts), locate him with Device Tracker. **Choice**: expose him (mail his record to the IBI, he is arrested) or **turn** him (call him; he becomes informant contact `lattice.mole`, who later sends C1 warning-sign mails for free: `b3.lattice.informant`). | B7, C3, F-MAIL | flag from either branch | 16,000 |
| S5 | **Carrier**: when the vanilla Revelation outbreak begins (Act 5), Wren calls: open three backbone nodes within one window and arm the sinkhole. C5 *Coordinated Breach* (same kind as E5, different layout). | C5 | puzzle solved before vanilla Act 5 Scene 7 would fire | 50,000 |
| S6 | **Hang Up**: with the outbreak contained, the intercept division's records are evidence. Mail the director's export history to the IBI, or delete Meridian's whole call-records archive so nobody can sell it again (Device Tracker stops working for everyone, including the player, for the rest of the game: a real price). | B1, C3 | either condition | 25,000 + ending `sinkhole` |

S5 success sets `b3.lattice.sinkholed`. The gate in `Run_Act5Scene7` (section 5) then runs
vanilla `Run_Act5Scene6` instead: `revelation_releasefailed = true`, no Game Over for a player with
loyalty 0, plus Sinkhole news ("Telecom engineers credited with halting Revelation"). S5 failure
leaves the vanilla outcome (uncontrolled release, Game Over) in place: the Lattice run can be lost.

Stats: `b3.sinkhole.mission_<n>`, `b3.ending.sinkhole`, `b3.lattice.turned_mole`,
`b3.lattice.burned_archive`. Achievements (`data/achievements/b3.json`): "Off the hook" (finish
Sinkhole), "Echo location" (finish Echoes), "Both sides of the wire" (finish both, across agents,
using lifetime stats), "Scorched earth" (burn the archive), "Double agent" (turn the mole).

## 4. Post-game and New Game+

### Endings
| Ending id | Where | Game continues? |
|---|---|---|
| `arc_revelation` | vanilla `Run_Act5Scene7` (uncontrolled release) | no (vanilla Game Over) |
| `arc_busted` | vanilla `Run_Act5Scene6` with loyalty -1 | no |
| `arunmor` | vanilla Act 6 last scene | yes |
| `echoes` | E5 | yes |
| `sinkhole` | S6 | yes |

`RiNgEndingReached ( id )` is called at each (two one-line hooks in vanilla scenes, one action in
F-BEATS). It records the ending in the profile file `ngplus.txt` (same folder and `key value`
format as A3's `lifetime_stats.txt`): `ending.<id> 1`, `ngplus.max_level N`.

### Post-game
After a continuing ending the agent keeps playing: BBS missions, C1, C3 and B4 keep running.
`b3.postgame` is set, which F-BEATS side storylines and B4 conspiracies may use as a condition. An
Uplink mail offers "a new identity" and explains New Game+ (available from the login screen).

### New Game+
* **Where**: the login screen's new-agent panel (A3 added the Hardcore toggle there) gets a
  **New Game+** toggle, shown once any ending is recorded in `ngplus.txt`. Next to it: a level
  selector (1 up to `max_level + 1`, capped at 3) and a **perk** picker.
* **Perks** (choose 1, plus 1 more per additional distinct ending recorded, max 3), defined in
  `data/ngplus/base.json`:

| Perk id | Effect at agent creation |
|---|---|
| `seed_money` | +8,000c starting balance |
| `old_tools` | Log Deleter V3 and Trace Tracker V2 installed |
| `hardened` | `Gateway Firewall (Level 1)` installed (C1) |
| `contacts` | starts with links to Night Owl Exchange and DNS Root Server B, and Wren knows you (Sinkhole invite needs no rating) |
| `reputation` | Uplink rating starts two steps up |

* **World at level N** (applied at world creation, so only in the new profile, as generator
  rules require): RiDiff overlay `trace_speed x (1 - 0.1N)`, `security_level +N` for generated
  corporate systems, `c1_aggression x (1 + 0.25N)`, `payment x (1 + 0.1N)`.
* **Story variations**: the Act 1 agents are different people (vanilla picks them randomly
  already); beats can test `ngplus_level` and `ngplus_ending` conditions (registered by B3 with
  `RI_REGISTER_COND`). Shipped variations:
  * after a previous `arc_revelation` ending, Echoes E5 adds a fourth Andromeda node;
  * after `sinkhole`, Wren recognises the player in her first call ("We've done this before,
    haven't we?");
  * at any NG+ level, the B7 HALCYON-7 Simulation Cluster's scenario archive contains a run log
    summarising the player's *previous* agent (handle, ending, date), generated from
    `ngplus.txt`. A quiet nod, no explanation.
* **Saves**: NG+ never deletes or modifies any save. The new agent is a new profile (A3 slots,
  Hardcore choice and backups all work as usual). Its level and perks are latched in save block
  `"B3.ngplus"` v1.

## 5. Code plan

### New files
| File | What |
|---|---|
| `reimagined/story/*` | F-BEATS engine (FRAMEWORKS.md), first built here |
| `reimagined/story/story_conds.cpp` | B3 conditions: `ngplus_level`, `ngplus_ending`, `vanilla_act` (current act/scene), `infected_count` |
| `reimagined/ngplus/ngplus.{h,cpp}` | `ngplus.txt` read/write, perks, world overlay |
| `reimagined/ngplus/ngplus_panel.{h,cpp}` | Login screen toggle, level and perk picker (buttons `ri_b3_ng*`) |
| `uplink/content/data/story/echoes.json`, `sinkhole.json` | The two storylines |
| `uplink/content/data/story/servers/*.json` | D2-b server templates created lazily by `server` actions (`andromeda_cell_1..4`, `meridian_switching`, `backbone_node_1..3`) |
| `uplink/content/data/contacts/b3.json` | Wren, the Arunmor chief, the mole |
| `uplink/content/data/ngplus/base.json` | Perks and level overlays |
| `uplink/content/data/achievements/b3.json` | Achievements |

### Hooks in original files (one line each, `ReImagined (B3):`)
| File | Where | Line |
|---|---|---|
| `world/generator/plotgenerator.cpp` | `Run_Scene` `default:` | `if ( RiStoryRunScene ( newact, newscene ) ) break;` |
| same | `Run_Act2Scene1`, before the player's offer is sent | `if ( RiStoryBlocksVanillaOffers () ) return;` (NPC part above it still runs) |
| same | `Run_Act2Scene3`, at the top of the player-facing part | same gate |
| same | `Run_Act5Scene7`, first line | `if ( RiStoryContainsOutbreak () ) { Run_Act5Scene6 (); return; }` |
| same | `Run_Act5Scene6` / `Run_Act5Scene7` / Act 6 last scene | `RiNgEndingReached ( "..." );` |
| `world/world.cpp` | `World::Update` | `RiStoryUpdate ();` |
| `game/game.cpp` | `Game::NewGame`, after the world is generated | `RiStoryNewGame (); RiNgApplyPerks ();` |
| `mainmenu/login_interface.cpp` | where A3 creates the Hardcore toggle | `RiNgPanelCreate (...)` / `Remove` |
| `world/message.cpp` | `Message::Send` | F-MAIL hook (built with F-MAIL) |

Read `plotgenerator.cpp` around each hook first: some of Act 2's player-facing code is mixed with
NPC code, and the gate must only skip the player-facing mail and mission.

### Save blocks
* `"B3.story"` v1: F-BEATS state (storylines, cast, beats, missions, flags, branch).
* `"B3.ngplus"` v1: level, perks, inherited ending flags.

### Strings
UI: `reimagined.b3.ng_toggle`, `ng_toggle_tip`, `ng_level`, `ng_perk_<id>`, `ng_perk_<id>_tip`,
`ng_perks_left`, `postgame_mail_subject`, `postgame_mail_body`. Story text lives in the story
JSON with keys `story.echoes.<beat>.<field>` and `story.sinkhole.<beat>.<field>` for locales.

## 6. Dependencies on other threads

| Needs | Status | If missing |
|---|---|---|
| F-COND, F-MAIL, F-BEATS | build here | none |
| B1 telecom + IBI, B7 Night Owl / HALCYON-7, B8 DNS roots, C3 tools | merged | none |
| C5 kinds (Log Forensics, Switchboard, Coordinated Breach) | Wave 4 beside B3 | missions fall back to "copy file X from server Y" (each puzzle beat has a `fallback` completion) so B3 can ship first |
| C1 threats (E3 consequence, S4 informant) | after B4/B5 | the `heat` action still records heat; informant mails are queued only when C1 exists (`RiDefenseAvailable()`) |
| D2-c/B6 missions | Wave 3 | not needed: story missions complete through F-BEATS, not `missiongenerator.cpp` |
| Script Daemon | Wave 3 | may comment on beats through a `daemon_say` action that is a no-op until the Daemon registers it |
| A10 | merged | achievements are data rows |

## 7. Test plan

* **Unit (`ri_b3_tests`)**: storyline JSON validates (every `after` target exists, no cycles,
  every mission has a completion); exclusivity gate (lattice blocks vanilla offers, loyalty
  blocks invite); outbreak gate picks Scene 6 only with `sinkholed`; `ngplus.txt` round trip;
  perk count by endings; overlay values.
* **Smoke**: `UPLINK_SMOKE_STORY=sinkhole:invite` (jump to the invite, screenshot the call
  screen), `sinkhole:carrier` with `UPLINK_SMOKE_STORY_AUTOSOLVE=1` (marks puzzles solved) then
  check Act 5 Scene 6 ran and no Game Over; `echoes:residue` screenshot of the mission list;
  save/load in the middle of each storyline.
* **NG+ smoke**: write a fake `ngplus.txt` with one ending, create an agent with NG+ level 1 and
  perk `seed_money`, check balance and save block.
* **Manual**: one full Sinkhole run and one full Echoes run on the Story difficulty preset with
  the debug date skip, before merge. Record total time and any stuck beat.
