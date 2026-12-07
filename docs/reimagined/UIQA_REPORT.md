# UI defect report (first sweep, 2026-12-07)

Method: `uitour` and `uiinteract` (see `UIQA.md`) on main as of 9ea8e09 + PRs up to #218, at player-style 1080p (960x540 logical), exact 1280x720 and 1920x1080 at 100%, plus the 9 Windows Direct3D 11 screenshots from the laptop (1024x768, build 9ea8e09). **Every one of the 117 tour screenshots at 1080p (player) was viewed**; the two other sizes were checked by the rules and spot-viewed (the same layouts, scaled), not screen by screen. The D3D11 shots show the same defects as the Linux OpenGL ones: nothing renderer-specific was seen.

Severity: **S1** blocks play or hides a control; **S2** looks broken or loses information; **S3** polish. "Owner" is the existing thread that should take it; "fix here" means this thread does it.

## S1

| # | Defect | Where | Owner |
|---|---|---|---|
| 1 | Tutorial question drawn under the Gateway link list, buttons unclickable; the dialog itself is see-through, link text shows through | tour `tutorial-question*`, rule `buried ri_c6_ask_yes` | PR 211 (fixed z-order; see-through background still open: restyle thread) |
| 2 | **Server screens have no window**: text and buttons float on the desktop background, a stray resize grip glyph hangs mid-screen, and an empty dark "ghost" box sits at the right of every server page | every `server-*` view, laptop 04/05/07 | polish thread (server glass window) |
| 3 | The tools menu (File Utilities ... Other) is drawn over server content: it hides Prev/Next, Done, Close, Exit buttons and table rows (Hardware Drivers row overlaps "Done"/"Prev") | server pages s11, s16, s18, s21, s440, t2 file server | layout thread |
| 4 | Controls under the dock: Close/Reply/Delete on Mail and Mission, Send mail Close, View Gateway on Monitor, Rivals rows and Follow buttons, FCC investigation buttons, News Exit, nuclear-war Close | rule `under-shell` (10 views) | layout thread (default placement must clear the dock) |
| 5 | Windows dragged past a screen edge are not clamped: 40-100% of the window can leave the screen; link buttons stay behind when a panel is dragged (`drag-orphan linksscreen_*`); some windows have no draggable top strip (Gateway links, Email, SendMail, Event queue, Contacts, Tutorial) | `uiinteract` `drag-lost`, `drag-orphan`, `drag-none` | layout thread (in progress) |
| 6 | Graphics options screen: the option rows continue off the bottom of the screen at 1080p (y 1100+), and rows show raw ids (`softwaremouse`, `uiscale`, `blur`) instead of captions | menu-graphics | polish thread |
| 7 | Main menu and all option screens have no glass window; "Valid User Names", "Hall of Agents", "Saves" float unaligned at mixed text sizes | menu-* | polish thread |
| 8 | Dock "Connection" tile opens a stub message ("arrives in a later ZephyrOS update") plus an empty dark panel | dock-connection | restyle thread (quick disconnect landed in #213) |

## S2

| # | Defect | Where | Owner |
|---|---|---|---|
| 9 | Several local screens open as an empty dark panel with no title or content (SCREEN id 330, and the empty ghost panel beside most local screens) | local-330, ghost panel in dock/local views | fix here once identified |
| 10 | Strings and labels at the left screen edge, outside any window ("Our support", "Admin", "Administration", "Console"); tool-menu slivers and `//` grips at x=0 (the "strip on the left edge") | server menu pages, laptop 03/04/06/09 | layout thread |
| 11 | Network overlay map sits on the Gateway link list: "Click on a link to qui" is cut by the map; the Connect/Cancel row lies outside the map frame | dock-network | restyle thread |
| 12 | Overlapping text: Agent Status footer ("Background: None" over "this agent"), Hardware text lines clipped while typing, Rivals window over the Gateway panel with its lower half under the dock | local-7, local-3, local-450 | polish thread |
| 13 | Placeholder content shipped: "Image not available" black boxes, stock page rows `date / bla`, SSN fields `logging on...` | server-t0-o30-s16/s18/s21/s24 | fix here (use glass placeholders), low risk |
| 14 | Tools panel: File_Copier / File_Deleter tool windows are tiny and overlap each other and the top bar; the green progress bar covers the CPY/DEL labels | laptop 08 | layout thread (tool window resize) |
| 15 | Resize: Memory screen at smallest size leaves memory blocks outside its frame; a few panels (Status, Market status line, Gateway Monitor message) report a collapsed frame in the harness | `resize-spill-min`, `resize-collapsed` | layout thread |
| 16 | BBS contract rows are drawn almost invisible (dim text on dark) when the rating is too low: unreadable at 1024x768 | laptop 06, server-t0-o39 | polish thread |
| 17 | Gateway page after log-on is nearly empty: one line and an OK button stranded mid-screen, OK far from the text | laptop 04, `server-t0-o35` | polish thread (server window) |

## S3

18 Register screen: the Done button and grip float away from the form. 19 World map: a column of tiny delete buttons at the right edge, `Plan` / `Overlay` tabs touch the frame. 20 Message box has no width limit on long words. 21 The Hardware panel's title is larger than every other panel's. 22 Several hidden buttons sit slightly below the screen (about 460 S3 `offscreen` findings: animation start positions, harmless but noisy).

## Raw findings and known list

Rules found 400 S1-S2 findings over the three sizes (about 150 distinct once the size is ignored). They are listed in `tests/reimagined/uiqa/known.txt`, so the modes pass today and fail on any **new** finding. The fix threads delete the lines they fix. Numbers 1-8 above account for roughly 60% of them.

## Why the laptop build was stuck at 9ea8e09

The Windows download (`uplink-windows-x64` artifact) is only published by the CI run on a push to main, and `ci.yml` cancelled every in-progress run when a newer one started, main included. Merges landed minutes apart, each cancelling the previous Windows build (runs for 8318a1c, aa74f71, 6ef2508, d389c6b and 423f0a8 were all `cancelled`), so no build finished after 9ea8e09. Fixed in this PR: cancel-in-progress now applies to pull requests only; main runs queue and complete.
