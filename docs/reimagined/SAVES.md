# Save slots, backups and Hardcore mode (A3)

Code: `uplink/src/reimagined/saveslots/`, lifetime counters in `reimagined/stats/`.
Unit tests: `tests/reimagined/test_saveslots.cpp` (`ri_a3_tests`).

## Files (under the user data folder)

| Path | What |
|---|---|
| `<handle>.usr` | live save, unchanged vanilla behaviour (autosave every minute, on logout, on exit) |
| `slots/<handle>/<name>.usr` | named slots, byte copies of a live save |
| `backups/<handle>/auto-<epoch>.usr` | rotating automatic backups: at most one per 10 minutes, newest 8 kept |
| `backups/<handle>/before-restore-<epoch>.usr` | the live save as it was just before a restore (never pruned) |
| `trash/` | slots you "deleted" or overwrote. Nothing is erased by the game. |
| `slots/<handle>/hardcore.flag` | marker so the menu knows a profile is Hardcore without loading it |
| `lifetime_stats.txt` | profile-wide counters for A10 (`key value` per line, see `stats/lifestats.h`) |

## Behaviour

- **In game:** the toolbar has a `Save` button (hidden for Hardcore agents). Type a name and press
  Save. Reusing a name replaces the slot without asking; the old copy is kept in `trash/` and the status line says so.
- **Main menu:** type or click the agent name, press `Saves`. Choose a slot or an automatic backup,
  `Load selected` (confirmation; the current save is backed up first), or `Delete slot` (confirmation;
  moves it to `trash/`). The agent then logs in as normal.
- **Normal mode (default):** being disavowed or arrested no longer overwrites the live save. The last
  autosave stays on file and the agent can log in again.
- **Hardcore mode:** the toggle on the login screen applies to *new* agents and is latched at the
  agent's first save (stored in the save's `A3.profile` extension block). A Hardcore agent keeps the
  original permadeath: the game-over state is saved. No slots, no backups, no Save button.
  Retire (already behind a confirmation) copies the file to `usersold/`, it never erases it.
- Gateway loss, the demo/warez endings and both Revelation endings still save as before.

## Lifetime counters added here

`a3.saves`, `a3.slot_saves`, `a3.slot_loads`, `a3.profiles_created`, `a3.hardcore_profiles_created`,
`a3.deaths_normal`, `a3.deaths_hardcore`. Add your own with `RiStatAdd ( "a4.routes_saved" )`.

## Crash-safe writes (Batch 6)

Code: `uplink/src/reimagined/platform/atomicfile.{h,cpp}`. Unit tests: `tests/reimagined/test_atomicfile.cpp` (`ri_atomic_tests`).

Every profile file the game rewrites at runtime is written the same way: write `<file>.tmp`, flush it to the
disk (`fflush` + `fsync`/`_commit`), then rename it over the real file (`rename`, or `MoveFileEx` with
`REPLACE_EXISTING | WRITE_THROUGH` on Windows). A power cut or crash leaves either the complete old file or the
complete new file, never half of one. This covers the live save `<handle>.usr` (`App::SaveGame`, which
writes `<handle>.tmp`, encrypts it in place, syncs it and renames it), `options`, `lifetime_stats.txt`,
`difficulty_custom.txt`, `ngplus.txt`, the music preferences, `locale.cfg` and the Hardcore marker.

- A leftover `.tmp` is **ignored**: `App::LoadGame` no longer falls back to `<handle>.tmp` (the old loader preferred
  it whenever the `.usr` looked invalid) and only logs it (`ReImagined: ignoring leftover ...`). The next save replaces it.
- If the rename fails (for example a virus scanner holds the `.usr`), the old save stays and the failure is logged;
  the game never truncates the live save in place.
- New code that writes a profile file: use `RiAtomicWriteText` / `RiAtomicWrite`, or for a streamed file `fopen(tmp)`,
  `RiFlushToDisk`, `fclose`, `RiReplaceFile`. Do not `remove()` the target first, and do not use `CopyFilePlain`
  onto a live file.
- Slot, backup and trash copies (`saveslots/slotfiles.cpp`) already copy to `.part` and rename.

## Golden save fixtures (Batch 6)

`tests/reimagined/fixtures/saveblocks/<tag>.v<version>.rixc` holds one tiny file per extension block version that has
shipped: a complete extension chunk (`RIXC` ... `RIXE`) with a single block in the exact byte layout that version
wrote. The smoke mode `savefixtures` (`tools/ci/smoke-linux.sh build/linux/bin build/smoke savefixtures`, also run by
the Windows smoke script) checks that

1. every registered block has a fixture for **every version from 1 to its current one**,
2. every fixture loads through the real chunk reader with nothing failed, skipped or unknown, and the block's
   loader consumes every payload byte,
3. what the loader took saves back and reloads to identical bytes (save, load, save).

So bumping a block's version fails CI until its fixtures exist, and an old version can never stop loading unnoticed.

**Policy**

- Adding a block: build, run `tools/dev/gen-save-fixtures.sh`, commit the new `.rixc` files.
- Bumping a block `vN` to `vN+1`: `<tag>.vN.rixc` must already be in the folder. Run the script to add `vN+1`. Never
  regenerate or edit an old fixture: it is the bytes that version shipped. The script never overwrites a file.
- A version that shipped without a fixture can only be rebuilt from the code that wrote it. Blocks only grow at the
  end, so add a row `{ tag, version, bytes to drop }` to `kLegacy` in `smoketest/savefixtures_smoke.cpp` (done for
  `C3.taps` v1, `C7.extort.resp` v1, `C1.defense` v1 and `HW.state` v1), or write the file by hand.
- Fixtures are generated from a new game (default state), so they prove the format and the version branches, not
  rich data. For a block with tricky content, hand-craft an extra fixture and name it with the version it exercises.
- Keep them small. They are made by the script, not checked in as big saves.
- The same mode also plants a truncated and a garbage `<handle>.tmp` next to a real save and checks the live
  `.usr` is unchanged, then logs in again with a garbage `.tmp` present.
