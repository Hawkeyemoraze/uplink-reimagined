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
