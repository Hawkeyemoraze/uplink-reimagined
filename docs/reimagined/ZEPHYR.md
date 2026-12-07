# ZephyrOS desktop shell

An original HUD that makes the gateway feel like a semi-modern desktop OS: a floating dock,
a menu bar, and rebuilt apps in their own windows. Approved spec (owner decisions):

- Every screen is rebuilt as a ZephyrOS app (full rewrite, phased).
- The dock is fixed at the bottom. Hovering a tile shows the app's name.
- GlassWire becomes the only look; the classic theme switch goes away.
- Each app has its own fixed accent colour.
- The rebuild order is Monitor, Network, Connection and Tools, then Mail, Missions, Browser,
  Gateway and Market.

Style is inspired by the owner's reference screenshots only: no names, text, art or branding
from them. Code: `uplink/src/reimagined/zephyr/`, slot `RI_SLOT_ZEPHYR` (39), Eclipse
button prefix `ri_zos_`.

## Phases

| Phase | Content | State |
|---|---|---|
| 1 | Framework: app registry, layout maths, drawing, dock, menu bar, window chrome; an opt-in preview over the classic HUD | done (PR 168) |
| 1b | The shell replaces the classic toolbar, top bar and mini map; hi-res app art; menu bar menus and dock menus; the classic theme switch is removed | done (PRs 179, 181) |
| 1c | Screens lay out below the menu bar (`WindowLayoutSetReservedTop`, `reimagined/ui/windowdrag.h`) | done (PR 188) |
| 2 | Rebuilt apps: Monitor, Network, Connection, Tools | |
| 3 | Mail, Missions, Browser, Gateway, Market | |
| 4 | Desktop widgets, polish, sounds, settings, the remaining classic screens | |

## How it works (phase 1b)

The shell is **on by default** and replaces the classic HUD. "Use the classic HUD" in the
ZephyrOS menu turns it off (hidden option `zephyr_shell` 0); the classic toolbar's Ops menu
→ **ZephyrOS** turns it back on. Smoke modes run with the shell on too; only a mode that turns it off captures the classic HUD.

- **Classic HUD hidden**: the bottom toolbar (and its mail / mission icons and feature
  buttons), the top-left date / location / speed bar and the mini map are *hidden, not
  removed*: they draw nothing and have no size, so the mouse never finds them, while
  `HUDInterface::Update`, the tutorial and Log off keep working. No HUD file is edited.
  Turning the shell off gives every hidden button its drawing and size back.
- **Dock**: fixed at the bottom centre. Tiles show the hi-res art, magnify under the mouse,
  show the app's name above the hovered tile, a dot under running apps and a badge on Mail and
  Missions. Apps with a dock menu open it above the tile.
- **Menu bar**: left, the ZephyrOS menu (About ZephyrOS, Save game..., Use the classic HUD,
  Log off), **Utilities** (every feature that had a toolbar or Ops button: Notes, Rivals,
  Stats, Stock, Accounts, Radar, Level, Standing, Learn, Guide, Snap lock, Reset windows, World
  speed, and contextual ones such as Redial while they apply) and the focused app. Right: the
  connection (IP or Offline), a red TRACE pill while a trace runs, the balance, the game speed
  control and the date and time. Items that would sit under the classic CPU meter move left of
  it; on a narrow screen the leftmost give way first.
- While the shell is on it reserves the menu bar's strip (`WindowLayoutSetReservedTop ( 22 )`,
  released when it turns off): sidebar panels, remote screens and tool windows are placed
  below it and dragging stops at it. The value is not saved, so the shell sets it every run.
- The menu bar and the dock stay in front of screens that reach into them, so they always
  answer the mouse; the open menu, About and the CPU meter stay in front of them.
- **About ZephyrOS**: drawn with the ZephyrOS window chrome; its red control closes it.

Until each app is rebuilt it opens the closest classic screen or offers a dock menu:

| App | Accent | Click opens |
|---|---|---|
| Gateway | `#3B82F6` | menu: Memory banks, Agent status |
| Terminal | `#64748B` | "arrives in a later update" note |
| Browser | `#F97316` | "arrives in a later update" note |
| Mail | `#22D3EE` | menu: New message..., then every message, newest first |
| Network | `#22C55E` | the large world map (replaces the mini map) |
| Missions | `#EF4444` | menu: every accepted mission ("No missions yet" when there are none), then "Rival hackers..." (the Rivals window, `RIVALGOALS.md`) |
| Tools | `#A855F7` | the run-software menu |
| Monitor | `#EC4899` | hardware screen |
| Market | `#EAB308` | menu: Stock market, Finances |
| Connection | `#14B8A6` | menu: Connection analyser, LAN viewer, IRC client (each only with its HUD upgrade) |

Menus hold at most 16 rows ("N more..." after that) and shorten long rows with "...".

## Hi-res art

Dock tiles and the ZephyrOS mark use 512 x 512 RGBA art in
`uplink/content/glasswire/zephyr/<app id>.tif` and `logo.tif`, drawn at 3x and downsampled by
`tools/art/zephyr_icons.py` (Pillow and numpy; `--sheet preview.png` writes a contact sheet on
the game's backdrop). The look is liquid coloured glass (owner request): a translucent tinted
body that is denser and brighter towards its rim, light pooling at the bottom, a crisp
refraction rim and corner crescents lit from the top left, and a frosted glass glyph that
glows into the body. The game loads the art as mipmapped textures (`zicons.*`), so tiles stay
sharp at every UI scale and render scale and smooth while they magnify. A theme can override
any of them in `<theme>/zephyr/`; a missing file falls back to the vector tile. Menus, labels
and the menu bar are vector shapes and text, which sharp scaling draws at full resolution.

## Theme

GlassWire is the only look: the Options screen no longer has a Theme button, and every
launch uses GlassWire when it is installed (`Init_Graphics` in `uplink.cpp`). The old theme
code stays for `RI_HUD_DEMO_CLASSIC` captures.

## Code map

| File | What |
|---|---|
| `zlayout.*` | Pure layout maths: dock magnification and hit columns, name label, menu bar packing (right, left, and around the CPU meter), speed control, drop-down and dock menus, menu widths, text shortening, window chrome hit testing, money and clock text. Unit tested (`ri_zephyr_tests`). |
| `zapps.*` | App registry: `RI_REGISTER_ZOS_APP ( app )` with id, UT name, accent, icon, screen or open function, running, badge, visible, order and dock menu (`ZMenuEntry` rows). |
| `zapps_default.cpp` | The ten apps above and their dock menus. |
| `zicons.*` | Loads the hi-res art as mipmapped textures (cached per name) and draws it. |
| `zdraw.*` | Drawing: rounded glass, tiles (art or vector), vector icons, badge, label, menu bar, menu titles, speed control, menus, window chrome with round close / minimise / zoom controls. Immediate-mode GL in logical pixels, so it goes through the render overhaul's `ri_*` shim and works with sharp scaling, the D3D11 presenter and CI's software renderer. |
| `zshell.*` | Runtime: hides and restores the classic HUD, Eclipse buttons for the menu bar, dock, pop-up menu and About window, created from the HUD-update hook (`RI_REGISTER_HUD_UPDATE`, `reimagined/core/hooks.h`) so no HUD file is edited. The Ops-menu toggle. |
| `zephyr_smoke.cpp` | Smoke mode `zephyr`. |

## Adding an app

```cpp
static const ZApp kMonitor = { "monitor", "reimagined.zephyr.app.monitor", "Monitor",
    0xEC4899, ZOS_ICON_MONITOR, SCREEN_HW, NULL, NULL, NULL, NULL, 80, NULL };
RI_REGISTER_ZOS_APP ( kMonitor );
```

The last field is an optional dock menu: `void Menu ( std::vector<ZMenuEntry> &rows )` adding
`ZMenuItem ( label, run, arg )` rows (`run` NULL: a disabled row). When it adds rows, a click
opens the menu instead of the app.

A rebuilt app replaces `screencode` / `open` with its own ZephyrOS window. The dock, the
running dot and the focused-app name in the menu bar follow automatically. New icons go in
`ZIcon` and `ZDrawIcon`, and their art in `tools/art/zephyr_icons.py`.

## Tests

- `ri_zephyr_tests`: dock layout (rest, magnification, hit columns, edge cases), label
  placement, menu bar packing (including around the CPU meter), drop-down and dock menu
  placement, menu widths, menu bar titles, text shortening (UTF-8 safe), chrome hit testing,
  money and clock text, registry checks.
- Smoke `zephyr`: the classic toolbar, date bar and mini map must be hidden and the dock at
  the bottom; hovers the Monitor tile (screenshot `zephyr-dock`) and clicks it (the hardware
  screen must open); opens the ZephyrOS menu (`zephyr-menu`), Utilities (`zephyr-utilities`)
  and the Mail dock menu (`zephyr-dockmenu`) and picks New message... (the send mail screen
  must open); picks About (`zephyr-about`) and closes it; pauses and resumes from the speed
  control; turns the shell off (every shell button must go, the classic HUD come back and
  the top strip be released, `zephyr-classic`). The reserved strip must be set while the
  shell is on. Key screens for `tools/ci/screenshot-diff.sh`: `zephyr-dock`, `zephyr-menu`,
  `zephyr-utilities`, `zephyr-about`.

## Polish: dock ease, glass menu, Tools window, glass server screens
- Dock magnification eases in (about 40 ms) and back out (about 200 ms) instead of snapping (`DockDraw`, `zshell.cpp`).
- Main menu screens get a glass card fitted around their buttons (`ui/mainmenuglass.*`, created by `MainMenuScreen::Create`).
- The Tools dock app opens `ztools.*` (`SCREEN_RI_TOOLS`), a glass local screen listing every program in memory by kind with a pill
  per version. Starting one keeps the window open; the close control closes it. As a local screen it moves, resizes and saves in presets.
- Every remote (server) screen sits in a glass window (`ui/remoteglass.*`, created in `RemoteInterface::RunScreen`, sized from
  `WindowLayoutRemoteBox`). The BBS rows no longer clear the backdrop and locked rows use the dim palette colour.
- Baselines: `zephyr/zephyr-tools`, `servers/server1-screen0`, `server5-screen1`, `server8-screen1/4/5` (CI `servers` step also visits Uplink Internal Services).
