# Tutorial and manual (C6-b)

Code: `uplink/src/reimagined/tutorial/`. Design: `design/C6_DIFFICULTY_TUTORIAL.md`.
Unit tests: `tests/reimagined/test_manual.cpp` (`ri_c6b_tests`). Smoke mode: `manual`.

## The manual (landed first)

A toolbar button **Manual** opens a screen in the right-hand panel. The title closes it, the second
row cycles **Software / Hardware / Screens / Systems**, `^` `v` scroll. Click an entry to read it,
**Back to the list** returns. The software shop's description pane has a **Manual** button that opens
the entry of the selected item.

### Where the text comes from (`manualdata.h`)

* `data/manual/*.json`: `{ "format": 1, "topics": [ { "id", "category", "title", "lines": [...] } ] }`.
  Used for hardware (`hw.cpu`), screens (`screen.map`) and systems (`sys.trace`).
* A `"manual": [ "line", ... ]` field on a **software** row (`data/software/*.json`) becomes topic
  `sw.<name>`; on a **hardware** row (`data/hardware/*.json`) topic `hw.<name>`. A mod documents its
  own tool next to its definition. `"manual_title"` overrides the title.
* Layers merge by id; fields a later layer leaves out are kept; `"remove": true` deletes a topic. Any
  other `category` a mod uses is listed after the four standard ones.
* Text is ASCII (the game draws Latin-1) and wrapped by the screen. Player-visible strings go through
  `UT ( "reimagined.manual.<id>.<line number>" )` and `...<id>.title`, so translations can replace them.

`ri_c6b_tests` fails if a shipped software row has no manual entry.

### Stats
`c6.manual_opened`.

## The interactive tutorial (C6-b part 2)

Toolbar button **Tutorial** (hidden once every chapter is done) opens the chapter list; the panel at the
top of the screen shows the running step. A new agent is asked once, a few seconds after the HUD appears:
**Yes** starts the first chapter, **Later** never asks again for that agent, **Classic tutorial** runs the
original `Tutorial` program. Answering **Yes** also makes the agent eligible for the four-contract
[opening-day chain](OPENING.md), offered three game minutes later; the other answers leave the normal sandbox.
Nobody is asked once any agent of the profile finished all chapters
(`c6.tutorial_completed`, in `lifetime_stats.txt`).

* The control to use gets a pulsing border (`RiTutHighlightDraw`, one call after `EclDrawAllButtons` in
  `app/opengl.cpp`; the smoke harness makes the same call so screenshots show it).
* The runner polls the step's F-COND condition every half second and moves on when it holds.
  **Skip step** moves on at once, **Show me** opens the screen named by `show_screen`, **Stop** leaves the
  chapter and keeps progress.
* Progress (chapters done, running chapter and step, asked flags) is saved in block `C6.tutorial` v1.
  Loading a save in the middle of a step restarts that step.

### Data: `data/tutorial/*.json`

```json
{ "format": 1, "chapters": [
  { "id": "gateway", "title": "Your gateway", "order": 1, "steps": [
    { "id": "memory", "text": "Click Memory.", "highlight": "hud_memory", "show_screen": "memory",
      "until": { "local_screen": "memory" } } ] } ] }
```

`highlight` is an Eclipse button name or a prefix with a trailing `*`. A chapter without steps, a step
without `id`, `text` or `until`, or a repeated step id skips the whole chapter with a `DATA :` message.
Chapter text is localised through `tutorial.<chapter>.<step>` and `tutorial.<chapter>.title`.

Conditions added for tutorials (besides F-COND's own): `route_length`, `local_screen`
(`map`, `hardware`, `memory`, `status`, `email`, `finance`, `mission`, `notes`, `manual`, ...) and
`since_step` (`{ "stat": key, "min": n }`: the lifetime counter grew by n since the step began).

### Shipped chapters
`gateway` (hardware, memory, finances, notes, a note, saving), `help` (the manual), and the practice
chapters `connect`, `route`, `access`, `files` and `logs`, which run against the Training Range.
`data/tutorial/advanced.json` adds `taskmanager`, `bank`, `lan`, `locks`, `dns`, `social`, `defence` and
`underground` (black market, tumbler, white hat audits). They need no practice server. A step the game
cannot check uses `{ "never": true }` (reading): the agent presses Skip step. Steps that run a tool the
agent may not own yet (DNS_Lookup, Social_Engineer, Route_Tap, Crypto_Tumbler) are skippable the same way.
Not yet: live practice for banks, LANs and puzzle locks (they would need their own range servers).

### The Training Range
Data: `data/story/servers/c6_training.json` (`c6_training_gate`, `c6_training_relay_a`,
`c6_training_relay_b`, all `lazy`, company "Uplink Training Range"). A chapter lists them under
`"setup": { "servers": [ids], "give": [ { name, type, version, size } ] }`; starting the chapter creates
the servers (so old saves get them), links them onto the map and hands over any program the agent
does not own (Hardcore agents may have none). Nothing is ever traced there (`trace_speed` 0).
The company is excluded from random missions (`RiWorldIsExcludedCompany`) and `RiHeatAdd` /
`RiHeatRaiseTo` ignore `corp:Uplink Training Range`. `{ip:Server Name}` in a step's `highlight` becomes
that server's address, so a step can point at its map node (`worldmap {ip:Training Range Gate}`).

### Stats
`c6.chapter_<id>`, `c6.tutorial_started`, `c6.tutorial_skipped`, `c6.tutorial_completed`.
