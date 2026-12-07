# UI QA: screen tour, interaction harness, screenshot review

> **TL;DR** Two smoke modes check what is on screen and what the mouse can reach. `uitour` visits every screen and saves a screenshot of each; `uiinteract` drags and resizes every window with the real mouse handlers. Both run geometry rules over the live button list after every step. A UI pull request is not done until its after-screenshots have been **looked at** and both modes pass.

## Why

Tonight's playtest hit a pile of bugs that every test passed: a tutorial dialog under the Gateway window (clicks went to the window), windows that cannot be dragged or leave their buttons behind, controls under the dock, server screens with no window. The smoke modes checked state, not the screen; baselines were re-baselined unseen; little real mouse input was tested.

## Run it

    tools/ci/smoke-linux.sh build/linux/bin build/smoke uitour uiinteract                       # default 1024x768 box
    SMOKE_SCREEN=1920x1080 SMOKE_PLAYER=1 tools/ci/smoke-linux.sh ... uitour uiinteract          # what a 1080p player gets (UI scale 2: 960x540 logical)
    SMOKE_SCREEN=1280x720  tools/ci/smoke-linux.sh ... uitour uiinteract                         # exact 1280x720 at 100%
    SMOKE_SCREEN=1920x1080 tools/ci/smoke-linux.sh ... uitour uiinteract                         # exact 1920x1080 at 100% (large-screen layouts)

Windows (Direct3D 11, the default renderer): `pwsh tools/ci/smoke-windows.ps1 -Modes uitour,uiinteract`. There the modes only report (`RI_UIQA_ADVISORY=1`) until a first Windows run has been reviewed and its findings are in the known list.

Output in `<out>/uitour/` and `<out>/uiinteract/`: `uiqa-findings.txt` and `.json` (severity, view, rule, button, detail), `tour-index.txt` / `interact-index.txt` (view -> screenshot), one PNG per view.

## What `uitour` covers

Login menu and its option screens (options, generic, network, theme, graphics, music, the team), the registration screen (every background choice is clicked and hit-tested), the tutorial question, the same question while the Gateway window is rebuilt under it (the PR 211 bug), a message box, every ZephyrOS dock app, every classic and registered local screen, and one server screen of every kind in the world (each distinct computer type + screen class, about 70 views).

## What `uiinteract` covers

Every local screen and a sample of server screens (30 windows): the window is dragged by its top strip to the four screen corners (150 px past the edge on purpose), then resized to its smallest and largest size with its corner grip. The dock is hovered tile by tile (each tile must report a hover). A screenshot follows every move.

How it handles a window: the window's parts are the panel's own buttons (`WindowLayoutPanelMembers`); the grab point is the first point on the top strip whose cursor is the move arrow (`WindowDragCursorAt`), so it never starts a resize from the 6 px edge band. After a drag or resize, what the moved window now covers is not `buried`: a player who drags or stretches one window over another meant to (`RiUiQaSetMovedWindow`). Each window starts from a reset layout (Reset windows puts windows on show back too). The waits between steps are short (`kSettleMs`) because the mode runs against the 120 s smoke watchdog; keep them short if you add steps.

## Rules (`reimagined/uiqa/uiqa.h`)

| Rule | Meaning | Severity |
|---|---|---|
| `buried` | a clickable button whose sample points are all covered by other buttons | 1 |
| `under-shell` | a clickable button under the dock or menu bar | 2 |
| `offscreen` | a button sticks out of the screen (a button still sliding in is judged where it stops) | 1 clickable and mostly gone, 2 clickable, 3 other |
| `spill` | a clickable button straddles the edge of a panel frame | 2 |
| `drag-none` / `drag-lost` / `drag-orphan` | window did not move / left the screen or the menu bar strip / part of it stayed behind | 1-2 |
| `resize-spill-*`, `resize-collapsed` | children outside the resized frame / frame collapsed | 2 |
| `hit` | a hit test found another topmost button (dock tile, registration choice) | 1 |

Severity 1-2 findings that are not in `tests/reimagined/uiqa/known.txt` fail the mode. Known lines (`view|rule|button`, digits as `#`) are findings tracked in `UIQA_REPORT.md`; whoever fixes a defect deletes its lines (or regenerates with `tools/dev/uiqa-known.sh <run dirs>` from clean runs). Never add a line to hide a new regression.

Not caught by the rules, so only by looking: see-through window backgrounds, text clipping, overlapping text, placeholder text, strips and artifacts at screen edges, cursor shapes, animation. That is what the screenshot review is for.

## Screenshot review (mandatory)

1. Run the tour at 1080p (player) and a small size; open every screenshot your change touches **and its neighbours**, at full size, and judge them: overlap, clipping, empty or see-through panels, controls hidden by the dock, stray text.
2. Accepting a baseline needs the review on record: `tools/ci/screenshot-diff.sh --update --reviewed "<what you saw>"` appends the image hashes to `tests/reimagined/screenshots/REVIEW.md`; the Checks workflow (`tools/ci/check-baseline-review.sh`) fails a PR that changes a baseline whose hash is not logged. `--update` without `--reviewed` refuses.
3. Say in the PR which screenshots you viewed and which defects you found.

## Extending

A new screen needs nothing: registered local screens and every server screen class are picked up. A window with its own drag or resize behaviour should expose the panel grips (`riwin_grip_*` / `riwin_rgrip_*`) so `uiinteract` finds it, or add its own stage. Rules live in `uiqa.cpp`; add a rule when a new class of bug escapes, with a known-list entry only if it cannot be fixed now.
