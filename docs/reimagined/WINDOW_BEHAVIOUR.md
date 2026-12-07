# Window behaviour (A8)

The task manager's tool windows (Password Breaker, Log Deleter, Trace Tracker,
Tutorial …) are groups of Eclipse buttons. They now behave like windows:

- **Click to front:** a click on any part of a tool window raises the whole window.
- **Drag from anywhere:** hold the left button on any part that is not a text
  field or a press-driven control (scroll bar, slider) and move at least 5 pixels:
  the window follows, keeping the grab point under the pointer. Releasing drops it
  and is not treated as a click.
- **Plain clicks are unchanged:** a click on the border still picks the program up
  to use it on a target (it follows the pointer; right click puts it down), Close
  still closes, and so on.
- Tools that could never be moved (Password Breaker, Dictionary Hacker, IP Lookup,
  IP Probe, Defrag) can now be dragged too.
- **Put down on screen:** once a tool window is no longer held by the mouse (put down or dropped after a
  drag), it is moved inside the area between the menu bar and the dock, like the panels below. A tool
  started where another one already sits is cascaded below it (`ToolSettle`).
- The ZephyrOS Tools menu closes on a press on anything outside it, so it never stays over a window you
  clicked (`SoftwareMenuMouseDown`).

## Panels and server screens (always movable, like a real OS)

The sidebar screen (status, memory, market monitor ...) and the server screen you are connected to are
windows too, with no edit mode needed:

- **Move:** drag the title bar, any part that does not take the press, or empty space inside the window's
  frame (a glass window's margin). The whole window moves as one.
- **Always on screen:** every drag, stretch, nudge and remembered place keeps the whole window on screen,
  below the ZephyrOS menu bar and above the dock (`WindowLayoutSetReservedTop` / `...Bottom`, set by
  the shell each frame; windows on show move in at once when the shell turns on). The bottom strip is the
  dock's whole click zone (`ZOS_DOCK_RESERVED`: the shelf plus the room its tiles rise into), since the dock
  takes every click there. When a strip goes away (the shell turned off), windows go back to where their screen or the player put them. A server screen keeps
  room for the glass drawn around it at the left and right screen edges (`RiRemoteGlassMargin`), so its title
  never ends up outside the glass. Eclipse draws no button left of or above the screen, so a window half off screen
  used to lose parts (the Gateway window vanished in a corner).
- **Resize:** the corner grips and the band just inside the window's edge. A screen that does not lay
  itself out never gets smaller than it was drawn for (its text would overlap); a list screen builds fewer
  or more rows; a *native* screen (below) reflows.
- **Pointer shapes:** real system cursors (SDL): move on a title bar, resize arrows on edges and grips,
  a hand on anything that clicks, a text beam in text fields (`GciSetCursorShape`, `WindowDragCursorAt`).
- **Native screens** call `WindowLayoutPanelBox` from their `Create` with their default box and minimum
  size, and lay everything out inside the box they get back (rows added later too). They are built again
  in the new box while an edge is dragged, and after a move. The Market Monitor works this way: it fits
  as many rows as the window holds and scrolls pages that are longer (the ^ and v buttons).
- **Buttons made later:** a moved or resized panel whose screen makes buttons after it was built (a list
  refilled, a page changed) gets them where the panel is now (`PanelFollow`, run every frame).
- **Rows that slide in** (server menus): the window is measured where its rows end up
  (`EclAnimationTarget`), so it can be dragged while they still move and they arrive in the moved window.
- **Reset windows** (Utilities) puts the windows on show back at once, not only the next ones.
- Remembered places are stored as the window's offset from where its screen built it, so a window pushed
  back on screen keeps exactly the place it shows.
- Window backgrounds are solid (the frost only tints them), so nothing behind a window shows through.

Bot: `window list|cursor <x> <y>|drag <x0> <y0> <x1> <y1>|open <screen>|inside|reset` (`BOT.md`).
Scenario: `tools\bot\scenarios\windows.ps1`. Smoke: `ui` and `startscreen` (`SMOKE_TESTS.md`).

## Where the code is

- `uplink/src/reimagined/ui/windowdrag.cpp`: finds the buttons of the window under
  the mouse, raises and moves them. Called from the mouse handlers in
  `uplink/src/app/opengl.cpp`.
- `lib/eclipse`: `EclStartRecording` / `EclStopRecording` (run a call that would
  move or raise buttons and only collect their names), `EclGetNumButtons`,
  `EclGetButtonAtIndex`, `EclMoveButtonBy`, `Button::HasMouseDownFunction`.

## For new tools

Implement `MoveTo` so that it positions and raises **every** button of the window
(all existing tools do). `windowdrag` records one `MoveTo` call to learn which
buttons belong to the window, so nothing else is needed. Name the buttons
`"<tool>_<part> <pid>"` as usual. A tool without `MoveTo` has to be added to
`nameprefixes` in `windowdrag.cpp`.
