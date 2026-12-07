# Extending Uplink ReImagined (F0-3 plumbing)

How a feature adds saved data, ids, tools, screens and HUD buttons without editing
the conflict hotspots. Code lives in `uplink/src/reimagined/core/`; unit tests in
`tests/reimagined/`.

All registries use static registration objects in the feature's own `.cpp`, so the
file only has to be compiled (CMake globs everything under `uplink/src`). A
duplicate key, or an id outside the reserved ranges, prints a
`ReImagined registry warning` at start-up and is rejected.

## 1. Reserved ids (`reimagined/core/ids.h`)

Every feature has a slot (`RI_SLOT_A5`, `RI_SLOT_B2`, ...). Ranges per slot N:

| Kind | Range for slot N | Vanilla uses |
|---|---|---|
| `OID_*` | `1000 + N*100` .. +99 (`RI_OID_FIRST(slot)`) | < 100 |
| local `SCREEN_*` | `100 + N*10` .. +9 (`RI_LOCALSCREEN_FIRST`) | < 20 |
| remote `SCREEN_*` (GenericScreen type) | `100 + N*20` .. +19 (`RI_REMOTESCREEN_FIRST`) | < 40 |
| NotificationEvent `TYPE` | `100 + N*20` .. +19 (`RI_NOTIFYTYPE_FIRST`) | < 20 |

Define your ids in your own header, e.g. `#define OID_RI_ROUTE ( RI_OID_FIRST(RI_SLOT_A4) + 0 )`.
Never renumber an id that has shipped in a save. Need a new slot? Append one to the
table in `ids.h` (slots 27 to 63 are free).

Eclipse button names are global strings: prefix yours `ri_<slot>_`, e.g. `ri_a5_note 3`.

## 2. Saved data: the extension chunk (`saveext.h`)

Saves are now `SAV63`. `Game::Save` appends one chunk after all vanilla data:
tagged, versioned blocks. Never add fields to an existing `Save()/Load()`.

```cpp
static void Routes_Save  ( FILE *file )              { /* fwrite ... */ }
static bool Routes_Load  ( FILE *file, int version ) { /* FileReadData ... */ return true; }
static void Routes_Reset ()                          { /* defaults */ }
RI_REGISTER_SAVE_EXTENSION ( "A4.routes", 1, Routes_Save, Routes_Load, Routes_Reset );
```

- `reset` runs before every new game and load, so old saves get defaults.
- Unknown tags, and blocks with a version newer than registered, are skipped.
- A failing or over-reading `load` resets just that feature; the rest still loads.
- Bump the registered version when your payload layout changes; `load` gets the
  stored version and branches on it. Optional 6th form: `RiSaveExtRegistrar` with a
  `shouldSave` callback to omit an empty block.
- A damaged chunk never blocks loading the vanilla game.
- **Golden fixtures are required** (CI `savefixtures` mode): a new block, or a version bump, needs
  `tests/reimagined/fixtures/saveblocks/<tag>.v<version>.rixc` for every version. Run
  `tools/dev/gen-save-fixtures.sh` and commit the new files; never edit an old one. See `SAVES.md`.

Saves from before SAV63 load unchanged. A SAV63 save is **not** readable by a stock
build (version check), as for any version bump.

## 3. Saved polymorphic objects (`objectregistry.h`)

`CreateUplinkObject` falls through to `RiCreateUplinkObject` for unknown OIDs:
`RI_REGISTER_UPLINK_OBJECT ( OID_RI_X, MyClass );`. Use this for classes that live
inside core containers (new scheduler events, ComputerScreens). Prefer a save
extension for feature-only state.

## 4. Task-manager tools (`toolregistry.h`)

`TaskManager::RunSoftware` now looks the software name up in the registry (vanilla
tools are registered at the top of `taskmanager.cpp`).

```cpp
RI_REGISTER_TOOL ( "DNS_Lookup", DNSLookup, RI_TOOL_NONE );
RI_REGISTER_TOOL_EXPR ( "X_Bypass", new SecurityBypass ( SECURITY_TYPE_X ), RI_TOOL_FOLLOWMOUSE );
```

The software itself (name, price, description) still comes from the tables in
`game/data/data.cpp` until D2-a moves them to data files.

## 5. Screens (`screenregistry.h`)

- Local: `RI_REGISTER_LOCAL_SCREEN ( SCREEN_RI_NOTEPAD, NotepadInterface );` or the
  `_FN` form with a factory that gets the index and may return NULL to refuse.
  Feature local screens are stored as `SCREEN_NONE` in the core save, so they are
  not reopened on load (and the save stays loadable without the feature).
- Remote: `RI_REGISTER_REMOTE_SCREEN_OID ( oid, Class )` for a new `ComputerScreen`
  subclass, or `RI_REGISTER_REMOTE_SCREEN_TYPE ( type, Class )` for a new
  `GenericScreen::SCREEN_TYPE`.

Vanilla screens keep their switch statements; the registry is the `default:` branch.

## 6. HUD toolbar buttons (`hudbuttons.h`)

```cpp
static const RiHudButton kNotes = { "ri_a5_notes", "Notes", "Show your notes",
    "hud/notes.tif", "hud/notes_h.tif", "hud/notes_c.tif",
    SCREEN_RI_NOTEPAD, NULL, NULL, 50 };
RI_REGISTER_HUD_BUTTON ( kNotes );
```

Buttons appear after the upgrade buttons, sorted by `order`, toggle their local
screen, and are highlighted while it is open. `visible` (optional) shows or hides
the button each frame.

Buttons with an `order` from 35 to 89 (`RI_HUD_OPS_FIRST` / `RI_HUD_OPS_END`) are not drawn on the
bar: they share one **Ops** button that opens a list above it (the Script Daemon is pinned to the bar).
Lower orders (Save, Redial, Notes) and higher ones (world speed) stay on the bar. Smoke tests that
click such a button use `RiHudActivate ( name )`, because the Eclipse button only exists while the
menu is open.

## 7. Scheduled notifications (`notifyregistry.h`)

`NotificationEvent::Run` dispatches every non-vanilla type through a registry:

```cpp
static void MarketTick () { /* ... */ }
RI_REGISTER_NOTIFICATION ( RI_NOTIFY_B5_MARKETTICK, "Stock market tick", MarketTick, 60 );
```

- Last argument `0`: one-shot, schedule it with `RiScheduleNotification ( type, minutesFromNow )`
  (`notifyschedule.h`).
- Last argument `> 0`: recurring every that many game minutes. The scheduler keeps one pending event
  alive: created after a new game or load if missing (so old saves pick the feature up) and re-armed
  after each run. Call `RiNotifyRequestEnsure ()` from your save-extension reset.
- A type in a save that nobody registered is dropped with a log line, never fatal.
- For events that carry data, still use a `UplinkEvent` subclass with a registered OID.

## 8. Per-frame tick and Return key (`hooks.h`)

```cpp
static void Daemon_Tick () { /* runs once per frame while the game is not paused */ }
RI_REGISTER_TICK ( Daemon_Tick );

static bool Daemon_ReturnKey () { /* true = the key was yours (mouse is over your prompt) */ }
RI_REGISTER_RETURN_KEY ( Daemon_ReturnKey );
```

The tick runs from `Game::Update` after the world and the interface. Use it to watch the game
without being a task or a visible screen (the Script Daemon polls traces and world events there).
Return-key hooks run before the remote screen sees Return; the first that returns true wins.

`RI_REGISTER_HUD_UPDATE ( fn )` runs once per frame while the in-game HUD is visible, also while
paused, right after the toolbar buttons are laid out. Use it to create or move your own HUD Eclipse
buttons (the ZephyrOS shell does).

## 8b. Player connect hook and option defaults

- `RI_REGISTER_PLAYER_CONNECT ( fn, order )` (`hooks.h`): runs when the player opens a connection, from
  `Connection::Connect`. Lower order first. Existing hooks are 10..70 in `core/connect_hooks.cpp`; use 100+ for new ones.
  Do not add calls to `world/connection.cpp`.
- `RI_REGISTER_OPTION_DEFAULT ( name, value, tooltip, yesorno, visible )` (`optiondefaults.h`): the default of a new
  option, set only when the options file lacks it. Do not add lines to `Options::CreateDefaultOptions`.

## 9. ZephyrOS dock apps (`reimagined/zephyr/zapps.h`)

`RI_REGISTER_ZOS_APP ( app )` puts an app on the ZephyrOS dock: id, UT name (the hover label),
fixed accent colour, icon, the screen or function it opens, and an optional dock menu. Hi-res
art goes in `uplink/content/glasswire/zephyr/<id>.tif` (`tools/art/zephyr_icons.py`). A new
HUD button registered with `RI_REGISTER_HUD_BUTTON` appears in the ZephyrOS Utilities menu by
itself. See `ZEPHYR.md`.

## What is not covered yet

- Window/screen *sizes* are not registered; screens position themselves.
