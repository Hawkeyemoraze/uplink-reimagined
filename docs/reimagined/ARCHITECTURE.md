# Uplink engine map (Dev CD v10.0 source)

A guide for anyone (human or Claude thread) changing this codebase. It answers
"where does X live", "what does a change to X ripple into", and "which areas will
two parallel features fight over". File paths are relative to the repo root.
Line counts are approximate.

Size: about 110,000 lines of C++ (2001 to 2007 era, C-style C++, no STL in game
code, fixed-size `char[]` buffers everywhere).

---

## 1. Repository layout

| Path | What it is |
|---|---|
| `uplink/src/` | The game (≈ 207 `.cpp`/`.h` pairs). Everything game-specific. |
| `lib/` | Introversion's own support libraries (see §3). Small, stable. |
| `contrib/` | Third-party code. Only `tcp4u.331`, `irclib`, `unrar/sha1.cpp` are still compiled; the rest (old SDL, gltt, FreeType 1, libtiff 3.7…) is legacy, replaced by vcpkg. |
| `uplink/bin/` | Dev CD runtime: the `.dat` data archives (+ old 32-bit DLLs, unused now). |
| `Installer/` | NSIS installer scripts and a second copy of the data. |
| `tools/language/` | `translate.pl` and `strings.txt` (string extraction, see `LOCALIZATION.md`). |
| `tools/` | Installer scripts, encrypt tool, slashsort (legacy). |
| `other/` | Game bibles 1 to 4, `revelation.doc` (plot breakdown by Act/Scene). Read these before touching the story. |
| `docs/` | Original Dev CD HTML docs. `docs/reimagined/` holds the new docs. |

## 2. Build graph (CMake targets)

```
uplink (exe)
 ├─ soundgarden ── SDL2_mixer, libmikmod
 ├─ gucci ──────── SDL2, FTGL, FreeType, libtiff, OpenGL/GLU
 ├─ eclipse ────── OpenGL
 ├─ vanbakel
 ├─ redshirt ───── unrar_sha1
 ├─ bungle
 ├─ mmgr          (memory tracker, compiled out by #if 0)
 ├─ tosser        (header-only containers)
 ├─ tcp4u         (contrib, multi-monitor networking)
 └─ irclib        (contrib, in-game IRC client)
```

## 3. Introversion support libraries (`lib/`)

| Lib | Role | Notes for modernization |
|---|---|---|
| `tosser` | `LList<T>`, `DArray<T>`, `BTree<T>` (string-keyed). Used by everything. | Header-only (`tosser.h` includes the `.cpp`s). Don't replace; too pervasive. |
| `eclipse` | **UI framework**: buttons identified by *string name*, with draw/mouse/click callbacks, captions, tooltips, and animations (move/resize/caption typing). No rendering itself. | `EclRegisterButton(x, y, w, h, caption, tooltip, name)` is called ≈ 1,600 times with **absolute pixel coordinates**. Central to A1, A2, A8. |
| `gucci` | **Platform layer + text + images.** `gucci_sdl.cpp` is the *only* file that touches SDL (window, GL context, event loop, timers, screen modes, screenshot). `gucci.cpp` = text via FTGL bitmap fonts (`glBitmap`). `image.cpp` = TIFF loading, scaling, `glDrawPixels`. | A1 starts here. A2 (clipboard, text input) starts in the event loop here. |
| `soundgarden` | Sound effects (WAV cache) and music (`SgPlayMod`), playlists (`sgplaylist.cpp`). | Only `soundgarden_sdlmixer.cpp` is live. `.uni` music goes through libmikmod. A9/D4 live here. |
| `vanbakel` | The in-game **task manager** core: registered tasks, CPU share per task, PIDs. | A7 lives here + `interface/taskmanager/`. |
| `redshirt` | Encryption/decryption of save games and of some `.dat` archives; SHA1 hashing (via `contrib/unrar/sha1.cpp`). Since D2-a also **overlays** (`RsMountOverlay`): mod folders/zips that shadow game files. | Saves = `RsEncryptFile`. Data archives = `RsLoadArchive`/`RsArchiveFileOpen` (looks in overlays, then loose files, then `.dat`). |
| `bungle` | Reads ZIP archives (the `.dat` files). `bungle_zip.cpp` (D2-a) reads standard deflated ZIPs for mods. | Mod archives are mounted through here. |
| `mmgr` | Memory tracking, disabled (`#if 0`). | Ignore. |

## 4. Runtime lifecycle

`uplink/src/uplink.cpp` (≈ 1,300 lines) owns start-up and shut-down:

```
main / WinMain
 └─ RunUplink
     ├─ Init_App        App object, paths (users/, userstmp/, usersold/), load .dat archives
     ├─ Init_Options    options file + command-line (+opt / -opt / !opt value)
     ├─ Init_Game       Game object (no world yet)
     ├─ Init_Graphics   app/opengl.cpp → GciInitGraphics (SDL2 window, GL state, callbacks)
     ├─ Init_Fonts      fonts.dat TTFs → GciLoadTrueTypeFont
     ├─ Init_Sound / Init_Music   soundgarden + playlists (music/*.uni)
     ├─ main menu       mainmenu/ screens
     └─ GciMainLoop     (lib/gucci/gucci_sdl.cpp)
          ├─ display()  → Eclipse draws every registered button
          ├─ events     → opengl.cpp mouse/keyboard → Eclipse callbacks
          └─ idle()     → App::Update → Game::Update
                           ├─ World::Update   date, EventScheduler, PlotGenerator
                           └─ Interface::Update  local/remote screens, task manager
```

New game: `Game::NewGame` → `WorldGenerator::GenerateAll` builds the whole world
once, at profile creation. **Generator changes only show up in new profiles.**

## 5. Subsystem map

### 5.1 Platform, window, input
- `lib/gucci/gucci_sdl.cpp`: SDL2 window/GL context, event loop, key/mouse
  translation, timers, display modes, screenshot. Printable keys arrive as
  `SDL_TEXTINPUT` (UTF-8 → Latin-1), control keys (Enter, Backspace, Tab, Esc,
  Delete) and F1 to F12 via `SDL_KEYDOWN`.
- `uplink/src/app/opengl.cpp`: registers the Gci callbacks; `keyboard()` routes
  keys to the highlighted editable Eclipse button (`textbutton_keypress`), Tab,
  Esc, backtick screenshot (`screenshot.bmp`); `specialkeyboard()` handles F-keys (F9 the same screenshot,
  F12 a timestamped one in `screenshots/`, see `POLISH.md`); mouse handlers
  forward to Eclipse.
- Options: `graphics_screenwidth/height/fullscreen/...` in `uplink/src/options/options.cpp`.

### 5.2 Renderer
Fixed-function OpenGL 1.x, immediate mode, drawn in **window pixel coordinates**.
- `uplink/src/app/opengl_interface.cpp` (≈ 1,500 lines): the shared draw callbacks
  for buttons, windows, borders, scrollbars, text boxes, the `SX()/SY()` scaling
  helpers (`windowScaleX/Y`, partial and rarely used: 67 call sites).
- `lib/gucci/gucci.cpp`: text (FTGL bitmap fonts → `glBitmap` at raster pos).
- `lib/gucci/image.cpp`: TIFF images → `glDrawPixels`, with CPU-side scaling.
- Custom draws scattered through the screens. Files that call `glBitmap`,
  `glDrawPixels`, `glScissor`, `glLineWidth`, `glLineStipple`, `glReadPixels`
  directly (all matter for A1): `app/opengl_interface.cpp`, `app/opengl.cpp`,
  `game/scriptlibrary.cpp`, `interface/localinterface/{lan,worldmap/worldmap,analyser,irc,evtqueue}_interface.cpp`,
  `interface/remoteinterface/{securityscreen,highsecurityscreen,sharesviewscreen,useridscreen,newsscreen,bbsscreen,cypherscreen,dialogscreen,logscreen}_interface.cpp`,
  `interface/remoteinterface/remoteinterfacescreen.cpp`, `interface/taskmanager/{tracetracker,uplinkagentlist}.cpp`,
  `mainmenu/{login,obituary,theteam}_interface.cpp`, `network/interfaces/*`.

### 5.3 UI layer
- **Eclipse buttons** are the widgets. A "screen" = a `Create()` that registers named
  buttons and a `Remove()` that unregisters them. Button names are string keys
  (`"email_title"`, `"hud_map"` …), so name collisions between features are real.
- `uplink/src/interface/interface.cpp`: owns `LocalInterface`, `RemoteInterface`, `TaskManager`.
- **Local interface** (your own gateway): `interface/localinterface/`.
  `localinterface.cpp` switches on `SCREEN_*` ids from `localinterface.h`
  (HUD, HW, MAP, MEMORY, STATUS, EMAIL, FINANCE, MISSION, SENDMAIL, CHEATS,
  EVTQUEUE, ANALYSER, GATEWAY, IRC, LAN). `hud_interface.cpp` = top bar, clock,
  software menu, the "upgrades" side buttons. `status_interface.cpp`,
  `finance_interface.cpp` (A6), `worldmap/` (A12), `phonedialler.cpp`.
- **Remote interface** (the computer you're connected to): `interface/remoteinterface/`.
  One `*screen_interface.cpp` per `SCREEN_*` type (38 types in `remoteinterface.h`:
  password, menu, BBS, file server, logs, records, shares, security, cypher,
  voice analysis, nuclear war, protovision, …). `remoteinterface.cpp` maps the
  world's `ComputerScreen` objects to these UI classes (≈ 50 `case SCREEN_` lines).
- **Task manager UI**: `interface/taskmanager/` one class per tool (Decrypter,
  Password_Breaker, Log_Deleter, Firewall_Disable, Dictionary_Hacker, LAN tools,
  Trace Tracker, Revelation…). `taskmanager.cpp::RunSoftware` maps software
  *names* to classes with a `strcmp` chain.
- **Main menu**: `uplink/src/mainmenu/` (login, options, graphics/sound/theme
  options, obituary, game-over screens, "the team").
- `interface/scrollbox.cpp`: reusable scrolling list.

### 5.4 Strings and text
- No string table. **All player-visible text is C string literals**, mostly passed
  straight to `EclRegisterButton`, `Message` (emails), `News`, `Mission` fields, or
  `sprintf` into fixed buffers. Biggest sources by area: `interface/**`,
  `mainmenu/**`, `world/generator/{missiongenerator,plotgenerator,newsgenerator,consequencegenerator,worldgenerator}.cpp`,
  `game/data/data.cpp` (software/hardware names and descriptions, ratings),
  `game/scriptlibrary.cpp` (scripted sequences).
- `tools/language/strings.txt`: extraction from v1.31 with **3,005 translatable
  strings** (`en:`) and **1,975 marked debug-only** (`en*:`), plus German examples.
  `translate.pl` rewrites sources (produces `-trans.cpp` copies). Good inventory
  for D1, but the method (patching literals) is not what D1 wants.
- Text is 8-bit (`char*`), rendered with FTGL `Render(const char*)`. Fonts come from
  `fonts.dat`. Non-Latin-1 locales need a UTF-8 text path in gucci + fonts with the
  glyphs.
- Hazards for D1: fixed buffer sizes (`SIZE_MISSION_DESCRIPTION 128`, etc.),
  strings used as **keys** (software names in `RunSoftware`, button names,
  `strcmp` on captions, mission `completionA..E` strings, company names), and
  strings built with `sprintf` word order. Saves store generated text (emails,
  news) in whatever language they were created in.

### 5.5 World model (game state)
- `uplink/src/world/world.cpp`: the `World` holds `BTree`s of `VLocation`s (IPs),
  `Company`s, `Computer`s, `Person`s, plus `Player`, `Date`, `EventScheduler`,
  `PlotGenerator`, `DemoPlotGenerator`, gateway defs.
- `world/computer/`: `Computer` (screens array, security, databank = files,
  logbank = logs, recordbank = records, trace speed/action), `BankComputer`,
  `LanComputer`, `Gateway`/`GatewayDef` (player hardware), `SecuritySystem`
  (types: proxy, firewall, encryption, monitor) and `SecurityMonitor`, `computerscreen/`
  (data side of every remote screen: password, menu, dialog, links, logs, BBS,
  cypher, high security, user id, shares list, disconnected…).
- `world/company/`: `Company` (+ stock, size, growth), `CompanyUplink` (the
  agency: missions list, hardware/software sales, news), `Mission`, `News`, `Sale`.
- `world/agent.h`, `player.h`, `person.h`: people. Agent has `links` (bookmarked
  IPs) and `codes` (known passwords **per IP**: A4 builds on these), missions.
  Player adds gateway, shares, rating, connection.
- `world/connection.cpp`: the current bounce route (`vlocations` list), trace
  state. A4 "saved routes" serializes this list.
- `world/scheduler/`: `EventScheduler` + events (arrest, shot by feds, seize
  gateway, install hardware, warning, attempt mission, run plot scene, change
  gateway, bank robbery, notification). C1 attacks and B4 random events become
  new event types here.
- `world/rating.cpp`: Uplink and Neuromancer ratings, score.
- `world/message.cpp`: emails.

### 5.6 Generators (mostly run once, at new-profile time)
| File | Lines | What |
|---|---|---|
| `world/generator/worldgenerator.cpp` | 4,250 | Fixed servers (Uplink, GCD, Social Security, Academic, InterNIC, Stock Market, Global Intelligence, Protovision…) and random companies/computers/people. **`GenerateCentralMedicalDatabase()` exists but its call is commented out** (B1 cut content). |
| `world/generator/missiongenerator.cpp` | 4,100 | BBS mission creation per type and the **completion checks**. B6 lives here. |
| `world/generator/plotgenerator.cpp` | 4,970 | The Revelation / ARC / Andromeda story as hard-coded Acts and Scenes, special missions, `specialmissionscompleted` bitfield (the 12 "special awards", A10). Index: `other/revelation.doc`. |
| `world/generator/langenerator.cpp` | 2,270 | LAN layouts. |
| `world/generator/newsgenerator.cpp` | 950 | News stories. B5 hooks here. |
| `world/generator/consequencegenerator.cpp` | 660 | Arrests, follow-up news, consequences of crimes. B5/C1 hook here. |
| `world/generator/recordgenerator.cpp`, `namegenerator.cpp`, `numbergenerator.cpp` | | People records, names (from `data/*.txt`), random numbers. |

### 5.7 Balancing and static data
- `uplink/src/game/data/data.h` + `data.cpp`: nearly every tunable. Sections:
  starting world/player conditions, counts generated at start, task timings,
  trace speeds, hack difficulties, **mission type probabilities, payments,
  minimum ratings**, NPC agent skills, event timings, upgrade stats, prices,
  rating tables, demo limits, fixed IPs, gateway physical locations, and the
  `SOFTWARE_UPGRADES[]` / `HARDWARE_UPGRADES[]` tables (names, versions, costs,
  descriptions).
- `uplink/src/app/globals_defines.h`: edition flags, version, `SAVEFILE_VERSION`,
  debug/cheat switches.

### 5.7a Data-driven content and mods (D2-a)
- `uplink/content/` is copied next to the exe by the build: `data/software/`, `data/hardware/`,
  `data/gatewaylocations/` (JSON, replacing the tables formerly in `data.cpp`), `mods/`, `mods-examples/`.
- `reimagined/mods/modloader.*` finds mods (`<exe>/mods/`, `<user dir>/mods/`, `$UPLINK_MODS_DIR`) and mounts
  each as a redshirt overlay. `reimagined/data/gamedata.*` merges the JSON files (base first, then mods)
  and backs the old `SOFTWARE_UPGRADES` / `HARDWARE_UPGRADES` / `PHYSICALGATEWAYLOCATIONS` names in `data.h`.
  Called once from `Load_Data` in `uplink.cpp`. Format and rules: `docs/reimagined/MODDING.md`.

### 5.8 Data files (`*.dat`)
ZIP archives, some encrypted with redshirt, loaded at start by `Init_App` and read
with `RsArchiveFileOpen("path/inside")`. Later archives override earlier ones
(`patch.dat`, `patch2.dat`, `patch3.dat`).
- `data.dat`: `data/*.txt` (wordlist, gateway defs, names, agent aliases, LANs `data/lans/`).
- `graphics.dat`, `loading.dat`: TIFF images (UI, world map, loading screens).
- `fonts.dat`: TrueType fonts. `sounds.dat`: WAV. `music.dat`: 6 MikMod `.uni` modules.
- `world.dat`: world map data/images.

### 5.9 Save system
- `App::SaveGame` (`uplink/src/app/app.cpp`) writes `users/<handle>.usr` to a temp
  file, `Game::Save` → `World::Save` → every object's `UplinkObject::Save(FILE*)`,
  then `RsEncryptFile`. `App::LoadGame` decrypts and calls `Game::LoadGame`.
- Binary format, field by field, in declaration order. `SAVEFILE_VERSION` is
  `"SAV62"` (min `"SAV56"`); `Load()` methods branch on the version string to read
  older layouts.
- Polymorphic objects are saved with an **object id** (`OID_*` in
  `uplink/src/app/serialise.h`) and rebuilt by `CreateUplinkObject()` in
  `serialise.cpp`. Every new saved class needs an OID and a factory entry.
- Paths: Windows `<exe dir>/users/`; Linux `~/.uplink/`. `usersold/` holds retired
  (disgraced/dead) agents; `userstmp/` is scratch.
- Options: `users/options` (plain text, `Options::Save`).

### 5.10 Audio
`lib/soundgarden` (see §3). Music playlists ("main", "action") are filled in
`uplink.cpp` (`Init_Music`, ≈ line 1100). Music volume is hard-coded
(`SgSetModVolume(20)`); the only sound option is `sound_musicenabled`. There is no
effects volume at all. A9 adds both.

### 5.11 Networking
- `uplink/src/network/`: optional multi-monitor mode (a second PC shows status
  screens), via tcp4u. Rarely used; can be left alone or removed later.
- IRC client: `contrib/irclib` + `interface/localinterface/irc_interface.cpp`.

### 5.12 Crash handling and debugging
- `uplink/src/ExceptionHandler.cpp` (Windows): writes `ERRORLOG.TXT` + `CRASH.DMP`
  (MiniDump) on a crash; now x86/x64 neutral.
- `debug.log` in the user folder; `DEBUGLOG_ENABLED` in `globals_defines.h`.
- `UplinkAssert` / `UplinkAbort` (in `app/globals.h`/`miscutils`).

---

## 6. Feature to code map

The original per-feature planning table (A1-D4 to primary files) is superseded by the hotspot table below
and by `WORK_ORDER.md` (which tasks own which files). For a built feature, read its own doc in
`docs/reimagined/` (e.g. `HARDWARE.md`, `MARKET.md`, `DEFENSE.md`, `LEGIBILITY.md`, `ECONOMY.md`, `ENDGAME.md`, `RIVALS.md`, `POLISH.md`); each lists its code under
`uplink/src/reimagined/`.

---

## 7. Conflict hotspots (read this before running features in parallel)

These files are touched by many features. Two threads editing them at once will
produce painful merges. The work order (`WORK_ORDER.md`) schedules around them and
the "foundation" tasks below exist to defuse them first.

| Hotspot | Why it's hot | Features that touch it | Defuse with |
|---|---|---|---|
| `game/data/data.h` / `data.cpp` | All tunables, software/hardware tables, mission tables | A7, A11, B1, B6, C1, C3, C6, D2 | **D2 data loader**: move tables to data files first, then features add rows, not code |
| `app/serialise.h` (OIDs) + `SAVEFILE_VERSION` | Every new saved class/field | A3, A4, A5, A10, B1, B2, B4, B5, C1, C3, C3-AI | **Save-extension block** (see F0-3): reserved OID ranges per feature + a tagged, versioned "extension chunk" at the end of the save so features never reorder core fields |
| `world/generator/worldgenerator.cpp` | Fixed servers + random world | B1, B7, B8, C1, D2 | D2 (servers from data) and a per-feature `Generate*` hook list |
| `world/generator/missiongenerator.cpp` | All mission types + completion checks | B3, B6, B8, C6, D2 | Mission-type registry (D2) |
| `world/generator/plotgenerator.cpp` | Story acts/scenes, special missions | A10, B3, C5 | One owner thread at a time |
| `interface/localinterface/localinterface.{h,cpp}`, `hud_interface.cpp` | Screen ids, HUD buttons | A5, A6, A7, A9, A10, A12, C1, C3-AI | Reserve `SCREEN_*` ids per feature; add a small HUD-button registry |
| `interface/remoteinterface/remoteinterface.{h,cpp}` | Screen type switch | B1, B2, B7, B8, C5 | Reserve `SCREEN_*` ranges; screen factory table |
| `interface/taskmanager/taskmanager.cpp` (`RunSoftware`) | `strcmp` chain of tool names | A7, A11, B8, C3, C3-AI | Tool registry table |
| `lib/eclipse/*`, `app/opengl_interface.cpp`, `app/opengl.cpp` | Widgets, drawing, input routing | A1, A2, A8 (and every new screen visually) | Land A1 + A2 + A8 early, sequentially, by one track |
| `lib/gucci/*` | Window, text, images | A1, A2, D1 (UTF-8 text), D3 | Same track as A1 |
| `lib/soundgarden/*`, `uplink.cpp` Init_Music | Audio | A9, D4 | Do together as one task |
| `uplink.cpp` init sequence | Start-up order | D1, D2, A3, A9 | Small, append-only edits |
| `options/options.cpp` | Option defaults | A1, A3, A9, C6, D1 | Append-only; one line per option |
| Every UI string | Text literals everywhere | D1 vs. everything | Do D1's *mechanism* early, then require new code to use it; bulk extraction in a quiet window |

Rules of thumb: put new code in new files, keep hotspot edits to a few registration lines, and follow the
conventions in `CLAUDE.md` and the working agreements in `WORK_ORDER.md`.
