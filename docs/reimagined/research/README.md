# Research notes: reference mods and assets

Prep research (docs only, no game code), gathered 2026-12-05 from public pages so that
future threads do not need to re-read the sources. **Facts and design summaries only.
No third-party code, text or assets were copied.** Each note ends with the exact links.

| File | Covers | Used by |
|---|---|---|
| [REFERENCE_PROJECTS.md](REFERENCE_PROJECTS.md) | UplinkUIScale, kesha4/UplinkOS_rus, link26 | A1, D1, B4/B5, B6 |
| [MOD_DESIGNS.md](MOD_DESIGNS.md) | FBI Mod, Central Medical Database, Uplink S01, VDPIN (modlink.net), TCRF cut content | B1, B2, B8 |
| [ASSETS.md](ASSETS.md) | UplinkHD world map, sxiii/uplink-music | D3/A12, D4/A9 |

## Corrections to assumptions in the brief

- **UplinkOS_rus is not a UI overhaul.** It is a Russian *translation* of the UplinkOS mod,
  done by binary-patching strings in the exe plus XML edits. Its only useful lesson for D1 is
  what *not* to do (see REFERENCE_PROJECTS.md). Our `UT()` pipeline already covers the need.
- **TCRF's Uplink page does not document a medical database or any cut servers.** It lists
  leftover *strings* only (cheats, demo, CD code card, obituary, anti-piracy). The medical
  database restoration is documented by the Central Medical Database mod instead, and the
  engine already has `GenerateCentralMedicalDatabase` (see WORK_ORDER W2-2).
- **Mod design detail is thin online.** modlink.net only gives one-line descriptions and a
  zip per mod. The FBI author's site was blocked to automated fetch (robots.txt) and the
  Introversion forum threads returned errors. Anything beyond the one-liners must be
  designed from scratch (which the brief says to do anyway), or the owner can read the
  mods' own readmes privately.

## Licence conflicts and cautions (read before using any of this)

Against the Uplink Developers License (see `../LICENSE_SUMMARY.md`):

1. **UplinkHD map (D3):** graphics by a third party, "as-is" with no licence or
   redistribution grant. Do not commit it to this repo or ship it. Fetch it on the owner's
   machine at build/install time, or get the author's permission. It also needs a
   purchased Uplink anyway (clause 2.1/2.2 spirit).
2. **sxiii/uplink-music (D4/A9):** no repository licence. Tracks carry their own authors'
   licences inside the files. Several are 1990s demoscene pieces by third parties.
   **Not safe to bundle.** Treat as optional user-supplied content for the custom
   track folder (which already exists, see `../AUDIO.md`).
3. **UplinkOS_rus:** ships original game files and mod files belonging to others
   (Cpt.McBacon, JesseTG). Don't copy anything from it. A non-English build can't be
   *distributed* without Introversion's written permission (clause 2.4); using a Russian
   locale privately is fine.
4. **Mods on modlink.net:** no stated licences. Reimplement designs only. Never copy their
   `.dat`/data files or text.
5. **UplinkUIScale:** no licence shown. Its author states they read the Dev CD source under
   the Developers License. Do not copy; our A1 works inside the engine (we own the
   source), so we don't need its `version.dll` proxy at all.
6. **link26:** MIT, so ideas and even code are legally OK, but it is a TypeScript/Next.js
   browser game with nothing reusable in C++. Ideas only.
7. **TCRF text** has no stated reuse terms; the string list is for facts only. The
   cut anti-piracy `WarezGameOver` path is relevant to licence clause 2.1: if the mod is
   ever distributed, a purchased-copy check must be added (it does not exist in the Dev CD).
