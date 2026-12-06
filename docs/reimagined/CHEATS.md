# Cheat / debug / test menu

Code: `uplink/src/reimagined/cheats/`. Smoke mode: `cheats`.

- **Off by default.** Enable with the Options toggle `game_cheat_menu`, or start with `RI_CHEATS=1` in the environment.
- **Open** with F1 in game, or the `Cheats` entry of the Ops menu (only listed while enabled).
- **Flag:** the first action marks the agent (`CHEAT.used` save block, never cleared). `RiAchievementsCheck` then does nothing for that agent: no achievements and no derived lifetime stats.
- **Pages:** Player (credits, rating, hardware, software, reveal map), Heat (fed/corp tiers, clear), World (speed, skip days, market crash/lift, C1 strike), Missions (spawn contracts, fill/clear inbox).
- **Command layer:** actions are a table with stable ids; `RiCheatRunById ( id, result )` runs one and is the entry point for scripted callers (the bot control mode can wrap it).
- **Add an action:** append a row to `kActions` in `cheats.cpp` and a function that fills the one-line result.
- Bot control (`UPLINK_BOT_DIR`): `cheat list` and `cheat <id>` (refused unless cheats are enabled).
- Not yet covered: ransomware case, story stage jump, starting background, complete mission.
