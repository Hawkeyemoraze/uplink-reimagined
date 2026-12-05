# Polish bundle (P7)

Code: `uplink/src/reimagined/polish/`. Tests: `tests/reimagined/test_polish.cpp` (`ri_p7_tests`) and
`RiPolishSelfTest` (run by the `features` smoke mode).

## What's new (changelog)

- Data: `data/changelog/*.json`, `{ "format": 1, "entries": [ { "id": 2, "version": "...", "date": "...", "lines": [ ".." ] } ] }`.
  `id` is a whole number that rises with every release. Files merge by `id` (later layers replace). Newest first.
- The main menu shows a **What's new** button while the newest `id` is above the one the profile last read
  (`p7.changelog_seen` in `lifetime_stats.txt`). Clicking it lists up to the 8 newest unread entries and marks
  everything read. Line text goes through `UT("reimagined.changelog.<id>.<n>", english)`.
- To announce a release, add an entry with the next `id`. No code change.

## World speed (1x / 2x)

- The **1x** button on the toolbar toggles 2x. It only changes how many real milliseconds one game second takes at
  normal speed (`Date::Update`: 1000 ms, 500 ms at 2x). The pause/fast/faster buttons are untouched.
- Stored in the profile counters (`p7.speed2x`, default off), so it survives restarts and applies to every agent.
- Traces and timed missions run on game time (scheduler events), so they scale with it and cannot be cheated:
  at 2x the player gets the same number of game seconds in half the real time. The Trace Tracker's countdown
  divides its real-time estimate by the factor to stay accurate.

## Search

The Manual and Notes screens have a **Find** box at the bottom. Every word you type must appear (case-insensitive)
in the entry's title or text. Manual: results from all categories, sorted by title; Back returns to the results.
Notes: matching lines from every page; click one to open its page. Clear the box to return to normal.

## Confirmations

Dialogs name what the action costs. Routine saves do not ask. On the Stock screen, selling shares below the
average price paid, or selling an option back for less than its premium, asks first and states the loss. See the PR description for the list.

## Screenshot key (F12)

F12 saves the current frame as `<user folder>/screenshots/uplink-YYYYMMDD-HHMMSS.bmp` (a `-2`, `-3` suffix if the
name is taken; nothing is overwritten) and the Script Daemon says where, in a running game. Code:
`platform/screenshot.cpp`. F12 used to save and quit; close the window to quit. Backtick and F9 still write the
single `screenshot.bmp`. Smoke and demo screenshots use the same `GciSaveScreenshot` capture.
