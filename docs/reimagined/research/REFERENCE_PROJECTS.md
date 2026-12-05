# Reference projects

## 1. paokkerkir/UplinkUIScale (A1)

Source: <https://github.com/paokkerkir/UplinkUIScale> (3 commits, 1 star, no licence shown).

**What it is.** A `version.dll` proxy for the *original/GOG/Steam* binaries (x86, built with
Visual Studio via `src\build.cmd`). It lays the UI out as if the screen were 1024x768 and
scales that to the native size.

**Scale rule.** `scale = min(width/1024, height/768)`; logical layout never below 800x600.
1920x1080 gives about 1.41, 3840x2160 about 2.81. Real resolution is set in
`UplinkUIScale.ini` (the in-game list only shows the logical size).

**Hooked functions and what each does** (this is the checklist of renderer touch points):

| Hook | Purpose |
|---|---|
| `SDL_ListModes` / `SDL_SetVideoMode` | Offer the game one logical resolution; open the real window at native size |
| `glBitmap` | Text glyphs: redraw as scaled textures |
| `glDrawPixels` | Images: redraw as scaled textures |
| `glScissor` | Clip rects to real pixel units |
| `glLineWidth` | Line widths to pixel units |
| `glLineStipple` | Stipple patterns to pixel units |
| `glReadPixels` | Pixel-unit conversion (screenshots/readback) |
| `SDL_PollEvent` / `SDL_GetMouseState` | Map mouse coordinates back to the logical layout |

**How it maps to our tree** (see ARCHITECTURE.md): we don't need a DLL proxy. The same
points exist in source: `lib/gucci/gucci_sdl.cpp` (window, GL context, events, screen
modes), `gucci.cpp` (FTGL text, `glBitmap`), `image.cpp` (`glDrawPixels`), and the
scattered custom draws in `game/scriptlibrary.cpp`, `lan`, `worldmap`, `analyser`, `irc`,
`evtqueue` interfaces. Cleaner in-engine options: render the logical frame to an FBO and
blit scaled, or replace `glBitmap`/`glDrawPixels` with textured quads, plus the mouse
mapping and `glScissor`/`glLineWidth` conversion above. Add the integer-scale and
DPI-aware options from the brief on top.

**Licence note.** Don't copy. Facts above are from its public README only.

## 2. kesha4/UplinkOS_rus (D1)

Source: <https://github.com/kesha4/UplinkOS_rus> (126 commits, public).

**What it actually is.** A Russian translation of the *UplinkOS* mod (GOG version) by one
author, in progress since 2006. Not a UI overhaul. Translation applies to new games only;
Steam is unsupported. Folders: `Installer_Files`, `TOOLS`, `data`, `docs`, `music`,
`uplinkHD`; plus game exe/dlls, `.dat` archives and IDA databases.

**String pipeline (a cautionary tale).**
- Hardcoded strings are patched directly in the exe (Radialix + IDA to find references).
- Some strings live in XML resources edited by hand; schema not documented on the page.
- UTF-8 Cyrillic is two bytes per letter, so every translation must fit the *original byte
  slot*; they shorten text, and a script swaps look-alike Latin letters to save bytes.
- Typed input stays English because the game can't switch keyboard layout.
- Known gaps: company names, person names, hacker aliases, voice-analyzer voices.

**Lessons for D1.** Our `UT(key, english)` + `locales/<code>.json` design removes the
byte-slot problem. Still worth checking: fonts for non-Latin scripts (`_meta.font`),
text input and IME (ties to A2), and **names and generated data** (companies, people,
aliases) which this project could not translate. Decide whether generator name pools are
localizable.

**Licence note.** Translation is free with credit, but the repo bundles Introversion
files and other authors' mod files. Don't copy. Distributing non-English builds needs
written permission (clause 2.4).

## 3. arvindjuneja/link26 (architecture ideas)

Source: <https://github.com/arvindjuneja/link26> (MIT, 95 stars, 40 commits). Working
titles GHOST26/SENTRY. A TypeScript/Next.js *browser* arcade cyber-career sim, homage to
Uplink. Red-team operator seat and blue-team SOC analyst seat; third seat planned.

**Ideas worth borrowing (design only):**
- **Deterministic engine.** Time, randomness and IDs are injected through a
  `CommandContext`; a pure reducer applies commands. Same seed gives the same world and
  inbox. Good model for the B4/B5 world simulation and for tests/replays.
- **Seeded generator** (mulberry32) for hosts, people, emitters.
- **Exposure engine.** Four channels (Network, RF, Footprint, Attribution) feed one
  "heartbeat" driven by the worst channel; gear reduces specific channels. Compare with C1
  (detection, notoriety) and the Trace model.
- **Evidence-card objectives.** Missions complete when the right evidence set satisfies a
  deterministic predicate, not free text. Good fit for B6 investigation missions.
- **Blue-seat cases.** Hand-authored archetypes each with malicious and authorised variant
  (False Positive / Benign TP / True Positive). Possible flavour for C1 defensive events.
- **Pre-generated content pack** (30 missions, codex cards, handler lines) served offline:
  matches D2's data-driven approach and the Script Daemon's flavour lines.
- Layout split: pure engine (`lib/game`, `lib/soc`) vs UI components.

Not applicable: web stack, Supabase, Cloudflare, LLM tier, iOS.
