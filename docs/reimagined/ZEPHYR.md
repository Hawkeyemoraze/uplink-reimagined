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
| 1 | Framework: app registry, layout maths, drawing, dock, menu bar, window chrome; an opt-in preview over the classic HUD | this PR |
| 1b | The shell replaces the classic toolbar, top bar and mini map (HUD code); the layout shifts below the menu bar; the classic theme switch is removed | next |
| 2 | Rebuilt apps: Monitor, Network, Connection, Tools | |
| 3 | Mail, Missions, Browser, Gateway, Market | |
| 4 | Desktop widgets, polish, sounds, settings, the remaining classic screens | |

## Turning it on (phase 1)

Ops menu → **ZephyrOS** toggles the preview. It is stored in the hidden option `zephyr_shell`
(0 by default). While it is on:

- **Dock**: centred at the bottom, floating above the classic toolbar for now. Tiles magnify
  under the mouse, the hovered app's name appears in a label above it, a dot shows under
  running apps, and Mail and Missions show a count badge.
- **Menu bar**: the ZephyrOS mark opens a menu with About ZephyrOS and Log off. The focused
  app's name sits next to it. On the right are the game speed control, the connection (IP or
  Offline), a red TRACE pill while a trace runs, the balance and the game clock. The bar
  covers the classic date, speed and log-off controls, takes over their jobs, and stops where
  the classic mini map begins.
- **About ZephyrOS**: the first window drawn with the ZephyrOS chrome. Its red control
  closes it.

Until each app is rebuilt it opens the closest classic screen:

| App | Accent | Opens for now |
|---|---|---|
| Gateway | `#3B82F6` | memory banks |
| Terminal | `#64748B` | "arrives in a later update" note |
| Browser | `#F97316` | "arrives in a later update" note |
| Mail | `#22D3EE` | newest message, or a new mail when the inbox is empty |
| Network | `#22C55E` | large world map |
| Missions | `#EF4444` | first accepted mission |
| Tools | `#A855F7` | the run-software menu |
| Monitor | `#EC4899` | hardware screen |
| Market | `#EAB308` | stock market monitor |
| Connection | `#14B8A6` | connection analyser, if the gateway has it |

## Code map

| File | What |
|---|---|
| `zlayout.*` | Pure layout maths: dock magnification and hit columns, name label, menu bar packing, speed control, drop-down menus, window chrome hit testing, money and clock text. Unit tested (`ri_zephyr_tests`). |
| `zapps.*` | App registry: `RI_REGISTER_ZOS_APP ( app )` with id, UT name, accent, icon, screen or open function, running, badge, visible, order. |
| `zapps_default.cpp` | The ten apps above. |
| `zdraw.*` | Drawing: rounded glass, tiles, vector icons (no art files), badge, label, menu bar, speed control, menus, window chrome with round close / minimise / zoom controls. Immediate-mode GL in logical pixels, so it goes through the render overhaul's `ri_*` shim and works with sharp scaling, the D3D11 presenter and CI's software renderer. |
| `zshell.*` | Runtime: Eclipse buttons for the menu bar, dock, ZephyrOS menu and About window, created from a new HUD-update hook (`RI_REGISTER_HUD_UPDATE`, `reimagined/core/hooks.h`) so no HUD file is edited. The Ops-menu toggle. |
| `zephyr_smoke.cpp` | Smoke mode `zephyr`. |

## Adding an app

```cpp
static const ZApp kMonitor = { "monitor", "reimagined.zephyr.app.monitor", "Monitor",
    0xEC4899, ZOS_ICON_MONITOR, SCREEN_HW, NULL, NULL, NULL, NULL, 80 };
RI_REGISTER_ZOS_APP ( kMonitor );
```

A rebuilt app replaces `screencode` / `open` with its own ZephyrOS window. The dock, the
running dot and the focused-app name in the menu bar follow automatically. New icons go in
`ZIcon` and `ZDrawIcon`.

## Tests

- `ri_zephyr_tests`: dock layout (rest, magnification, hit columns, edge cases), label
  placement, menu bar packing, chrome hit testing, money and clock text, registry checks.
- Smoke `zephyr`: turns the shell on, hovers the Monitor tile (it must report the hover;
  screenshot `zephyr-dock`), clicks it (the hardware screen must open), opens the ZephyrOS
  menu and picks About (screenshots `zephyr-menu`, `zephyr-about`), closes About with its
  close control, pauses and resumes from the speed control, then turns the shell off (every
  shell button must go).
