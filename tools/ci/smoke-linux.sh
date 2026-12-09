#!/usr/bin/env bash
# ReImagined: F0-4 smoke tests for Linux (CI and local use).
#
#   tools/ci/smoke-linux.sh [BIN_DIR] [OUT_DIR] [MODES...]
#
# BIN_DIR defaults to build/linux/bin, OUT_DIR to build/smoke, MODES to
# "menu saveload". Each mode runs the real game under Xvfb with a fresh HOME,
# so no existing ~/.uplink profile is read or touched. Needs xvfb-run;
# ImageMagick (convert) is optional and turns the BMP screenshots into PNGs.
set -uo pipefail

BIN_DIR=$(realpath "${1:-build/linux/bin}")
OUT_DIR=$(realpath -m "${2:-build/smoke}")
shift 2 2>/dev/null || shift $#
MODES=("$@")
[ ${#MODES[@]} -eq 0 ] && MODES=(menu saveload security features missions pacing story b3 ngplus puzzles difficulty manual ui underground c7 ransom tutorial opening hardware bounce pursuit economy worldecon rivalgoals rivalsui missiontemplates missionsweep savefixtures demo endgame endgame_nameless coverup botplay timetrial swbalance playtest zephyr startscreen gatewaylinks disconnect uitour uiinteract)

# Batch 6: golden save fixtures live in the repo (the savefixtures mode reads them)
export RI_SAVE_FIXTURES=${RI_SAVE_FIXTURES:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/tests/reimagined/fixtures/saveblocks}

# A fixed world so a mode never fails because the random world lacked something; RI_SMOKE_RANDOM=1 or an
# explicit UPLINK_SEED overrides. UPLINK_NO_DIALOGS: a failed assert exits non-zero instead of waiting for a click.
[ "${RI_SMOKE_RANDOM:-0}" != "1" ] && export UPLINK_SEED=${UPLINK_SEED:-1}
export UPLINK_NO_DIALOGS=1
# UI QA (uitour, uiinteract): findings listed here are known and tracked; new severity 1-2 findings fail the mode
export RI_UIQA_KNOWN=${RI_UIQA_KNOWN:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/tests/reimagined/uiqa/known.txt}

TIMEOUT_SEC=${SMOKE_TIMEOUT_SEC:-120}
# SMOKE_SCREEN=WxH picks the screen size. Default: the game's logical screen is exactly that size (UI scale 100%) inside a
# slightly larger Xvfb (a window must fit the desktop). SMOKE_PLAYER=1 plays like a player: an Xvfb of exactly WxH, borderless
# fullscreen and the automatic UI scale, so the logical size is whatever a real 1080p or 768p display would give.
FS_ARG="-graphics_fullscreen"
SIZE_ARGS=""
XVFB_SCREEN=1024x768
if [ -n "${SMOKE_SCREEN:-}" ]; then
    if [ "${SMOKE_PLAYER:-0}" = "1" ]; then
        FS_ARG=""; SIZE_ARGS="+graphics_fullscreen +graphics_borderless !graphics_screenwidth ${SMOKE_SCREEN%x*} !graphics_screenheight ${SMOKE_SCREEN#*x} !graphics_uiscale 0"
        XVFB_SCREEN=$SMOKE_SCREEN
    else
        SIZE_ARGS="!graphics_screenwidth ${SMOKE_SCREEN%x*} !graphics_screenheight ${SMOKE_SCREEN#*x} !graphics_uiscale 100"
        XVFB_SCREEN="$(( ${SMOKE_SCREEN%x*} + 80 ))x$(( ${SMOKE_SCREEN#*x} + 120 ))"
    fi
fi
mkdir -p "$OUT_DIR"
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}

summary() { [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$*" >> "$GITHUB_STEP_SUMMARY"; return 0; }
summary "### Smoke tests (Linux)"

mkdir -p "$OUT_DIR"
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}

summary() { [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$*" >> "$GITHUB_STEP_SUMMARY"; return 0; }
summary "### Smoke tests (Linux)"

failed=0
for mode in "${MODES[@]}"; do
    out="$OUT_DIR/$mode"
    home="$OUT_DIR/$mode/home"
    rm -rf "$out"; mkdir -p "$home"

    echo "::group::smoke test: $mode"
    start=$(date +%s)
    # Outer timeout is a backstop; the game has its own watchdog (exit code 2).
    ( cd "$BIN_DIR" && HOME="$home" timeout $((TIMEOUT_SEC + 30)) \
        xvfb-run -a -s "-screen 0 ${XVFB_SCREEN}x24" \
        ./uplink $FS_ARG $SIZE_ARGS \
        "--smoketest=$mode" "--smoketest-out=$out" "--smoketest-timeout=$TIMEOUT_SEC" \
        > "$out/console.log" 2>&1 )
    rc=$?
    secs=$(( $(date +%s) - start ))

    log="$home/.local/share/uplink-reimagined/debug.log"; [ -f "$log" ] || log="$home/.uplink/debug.log"
    [ -f "$log" ] && cp "$log" "$out/debug.log"
    grep -h '\[smoketest\]' "$out/debug.log" 2>/dev/null || echo "(no [smoketest] lines; see console.log)"
    if [ $rc -ne 0 ]; then
        echo "--- last lines of debug.log ---"; tail -n 60 "$out/debug.log" 2>/dev/null
        echo "--- console.log ---"; tail -n 30 "$out/console.log"
    fi
    echo "::endgroup::"

    if command -v convert >/dev/null; then
        for bmp in "$out"/*.bmp; do [ -f "$bmp" ] && convert "$bmp" "${bmp%.bmp}.png" && rm -f "$bmp"; done
    fi
    rm -rf "$home"   # profile and saves; the plain round-trip saves stay in $out

    if [ $rc -eq 0 ]; then
        echo "PASS  $mode (${secs}s)"; summary "- ✅ \`$mode\` passed in ${secs}s"
    else
        echo "::error title=Smoke test $mode failed::exit code $rc after ${secs}s (2 = watchdog timeout, 124 = hung)"
        summary "- ❌ \`$mode\` failed (exit code $rc) after ${secs}s"
        failed=1
    fi
done
exit $failed
