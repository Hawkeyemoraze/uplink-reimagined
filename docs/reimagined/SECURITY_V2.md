# Security v2 systems (B2)

Non-password security puzzles defined in data. Code: `uplink/src/reimagined/security/`.

| Piece | Where |
|---|---|
| Definitions | `data/security/*.json` (base: `uplink/content/data/security/base.json`), merged like other D2 data |
| Saved screen | `SecurityPuzzleScreen`, OID `OID_RI_SECURITYPUZZLESCREEN` (slot B2) |
| UI | `SecurityPuzzleScreenInterface` + a puzzle *kind* (`RiPuzzle` subclass) |
| Kinds | `lightsout` (VDPIN lattice), `progression` (pattern lock) |
| Crackers | `VDPIN_Breaker`, `Sequence_Analyser` (shop rows in `data/software/securityv2.json`) |
| Save | `B2.security` extension block (placement on/off + per-game salt) |

## Placement

When the player first connects to a computer, every system whose placement rule
matches is added (deterministic per game, idempotent). Only games started with this
build place systems; older saves keep their computers. Modes:

* `high_security`: appended to each high-security screen (max 5 entries). Solving
  grants `grant_level` and returns; *Cancel* returns without access.
* `after_login`: inserted between the first password/user-id screen and its target.
  The login's security level is kept.

## Trace

* `on_open` (default false): opening the puzzle starts a trace if a monitor runs.
* `on_tool` (default true): starting a cracker starts a trace if a monitor runs.
* `lockout_seconds`: running out of moves/answers starts a trace, or brings the next
  trace hop this much closer. The puzzle re-arms.
* `tool_ticks`: CPU ticks per cracking step, times difficulty, divided by version.

## Format

```json
{ "format": 1, "systems": [ {
    "id": "vdpin", "kind": "lightsout",
    "name": "Vault Door PIN lattice",          // high-security list caption
    "title": "Vault Door PIN lattice",         // puzzle screen subtitle
    "help": [ "line", "line" ],                // up to 3 wrapped lines
    "software": [ "VDPIN_Breaker" ],           // crackers that work on it
    "grant_level": 1,
    "params": { "size": [4,5,5,6,6], "scramble": 6 },   // number, or one value per difficulty 1..5
    "trace": { "on_open": false, "on_tool": true, "lockout_seconds": 20, "tool_ticks": 70 },
    "placements": [ { "computer_types": ["bank"], "mode": "high_security",
                      "chance": 100, "difficulty": [2,4],
                      "companies": [], "exclude_companies": [] } ]
} ] }
```

Patching by `id`: given fields replace, `"placements"` replaces the whole list,
`"remove": true` deletes, `"replace": true` starts over. Bad entries are skipped
with a `DATA :` line in `debug.log`.

`computer_types`: `public_access internal_services mainframe bank personal voice_phone lan any`.

Kind params:

* `lightsout`: `size` (3..8), `scramble`, `move_factor`, `move_bonus`
  (moves allowed = shortest solution * factor + bonus).
* `progression`: `registers` (1..5), `strikes`, `rules` (any of `arithmetic geometric
  fibonacci alternating squares increasing_step primes double_plus`).

Text (`name`, `title`, `help`) is translatable with keys `security.<id>.name|title|help`.

## Adding a kind (code)

Subclass `RiPuzzle` (`securityv2.h`), register with `RI_REGISTER_PUZZLE_KIND("name", Class)`.
A new cracker program needs a tool registration (see `securityv2_tools.cpp`).

## Tests

`ri_b2_tests` (tests/reimagined) and smoke mode `security` (`tools/ci/smoke-linux.sh`).

## Starter-safe targets

The target of any contract with minimum rating 2 or less (the starting jobs included), on the Uplink board or already taken, never gets a puzzle: the starting tools cannot pass one. The `botplay` smoke mode checks it.
