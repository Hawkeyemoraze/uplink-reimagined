# Assets (D3 hi-res map, D4/A9 music)

## UplinkHD hi-res world map (D3, A12)

- Page: <https://community.pcgamingwiki.com/files/file/2393-uplinkhd-high-resolution-world-map/>
- Author mudrpudr, v1.0, created 25 Apr 2011 (original release on the Introversion forums).
  Zip of retouched DEFCON-style **small and big world maps** plus a **new mask** that limits
  server placement to places with real internet usage. Pixel size and file size not stated.
- Requires Uplink 1.51+. Install: extract into the game's `graphics` folder. In-game,
  disable `defaultworldmap`; existing profiles may need a new agent to see the change.
- Recommended without UI "Overhaul" mods.
- **Licence:** provided "as-is", no redistribution terms. Treat as **not redistributable**:
  don't commit it; let the installer/updater fetch it, or ask the author.

**Integration (checked against our source).**
- The engine already has two map sets selected by option `graphics_defaultworldmap`
  (`options.cpp`, `game.cpp`): `worldmapsmall.tif` / `worldmaplarge.tif` and the DEFCON
  variants `worldmapsmall_defcon.tif` / `worldmaplarge_defcon.tif`, used in
  `worldmap_interface.cpp`, `nuclearwarscreen_interface.cpp`, `nearestgatewayscreen_interface.cpp`.
- World generation reads `worldmaplarge_mask_defcon.tif` / `worldmaplarge_mask_new.tif`
  (`worldgenerator.cpp:78-81`) to place servers: the pack's mask maps onto this.
- Plan: first confirm the pack's filenames and dimensions (the layouts in
  `worldmap_layout.cpp` assume fixed pixel sizes). Either add a third map set option or
  load higher-res textures scaled to the existing logical map size, so server coordinates
  (stored as logical map positions) stay valid for old saves. Real zoom (A12) should then
  sample the high-res texture. Generator mask changes only affect **new** profiles.
- Depends on A1 scaling (T1) as noted in WORK_ORDER W2-4.

## sxiii/uplink-music (D4, A9)

- Repo: <https://github.com/sxiii/uplink-music> (4 commits, public, no licence file).
- Contents: music from Uplink and its Bonus CD in source tracker formats (S3M, MOD, XM):
  `A94FINAL.S3M`, `PINK.XM`, `clouds` (README says `.xm`, listing shows `.s3m`),
  `mystique.s3m`, `myst2.s3m`, `myst3.s3m`, `serenity.s3m`, `symphonic.mod`. Includes both
  used and unused tracks. The file list may be incomplete. Dates range 1994-1998.
- **Licence:** the README says tracks are under their authors' own licences stated in the
  files; no blanket grant. **Do not bundle.**
- The shipping game already has its soundtrack in `music.dat` (MikMod `.uni`) and our
  pipeline plays it (see `../AUDIO.md`).

**Integration.** Nothing needed for D4: SDL2_mixer already decodes `mod xm it s3m`. For A9
custom tracks, users drop these files into `%APPDATA%\UplinkReImagined\music\` and
"Rescan". A9 could offer a documented, optional "download extra tracks" helper that
fetches from the repo on the user's machine, only after checking the licence per file.
Credit authors from the files' embedded metadata in the playlist UI.
