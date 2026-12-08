#!/usr/bin/env bash
# ReImagined: run smoke modes over many worlds, to find world-dependent crashes and flaky checks
# (docs/reimagined/BUG_PATTERNS.md, group 2).
#
#   tools/ci/seed-sweep.sh [options] [MODES...]
#     --bin DIR      game binaries (default build/linux/bin)
#     --out DIR      output folder (default build/seed-sweep)
#     --count N      how many seeds (default 8)
#     --seeds "a b"  exactly these seeds
#     --daily        seeds derived from today's date (UTC): a different set every day, the same all day.
#                    This is the default, so the nightly job keeps visiting new worlds.
#     --random       fresh random seeds (for a local flake check of a new mode before you push)
#
# Why: CI's regular smoke runs use world 1 and its seed sweep the same four seeds on every push. That
# keeps them stable, but it means the same five worlds are tested for ever. The crashes in PRs 55, 140,
# 141 and 149 only happened in some worlds and were found by luck. This script tries new worlds each time
# and prints the exact replay command for every failure.
#
# Flake check for a new or changed smoke mode (DEVTOOLS.md): tools/ci/seed-sweep.sh --random --count 5 <mode>
# Exit: 0 all passed, 1 at least one seed failed.
set -uo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
BIN=build/linux/bin; OUT=build/seed-sweep; COUNT=8; SEEDS=""; HOW=daily; MODES=()
while [ $# -gt 0 ]; do
    case "$1" in
        --bin) BIN=$2; shift ;;
        --out) OUT=$2; shift ;;
        --count) COUNT=$2; shift ;;
        --seeds) SEEDS=$2; HOW=given; shift ;;
        --daily) HOW=daily ;;
        --random) HOW=random ;;
        -h|--help) sed -n '2,22p' "$0"; exit 0 ;;
        *) MODES+=("$1") ;;
    esac
    shift
done
# World-dependent modes: they generate a world and walk missions, story, generators and saves.
[ ${#MODES[@]} -eq 0 ] && MODES=(saveload missions story b3 puzzles features pentest coverup missiontemplates missionsweep tutorial)

if [ -z "$SEEDS" ]; then
    if [ $HOW = daily ]; then base=$(( $(date -u +%Y%m%d) % 100000 * 10 )); else base=$(( (RANDOM << 15 | RANDOM) % 900000 + 1000 )); fi
    # stay clear of the seeds CI always uses (1, 101, 202, 303, 404)
    for i in $(seq 1 "$COUNT"); do SEEDS="$SEEDS $(( base + i * 7919 % 100000 + 1000 ))"; done
fi

echo "seed sweep: seeds$SEEDS"
echo "            modes ${MODES[*]}"
summary() { [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$*" >> "$GITHUB_STEP_SUMMARY"; return 0; }
summary "### Seed sweep"; summary ""; summary "Seeds:$SEEDS"; summary ""

fails=()
for seed in $SEEDS; do
    for mode in "${MODES[@]}"; do
        if UPLINK_SEED=$seed "$ROOT/tools/ci/smoke-linux.sh" "$BIN" "$OUT/seed-$seed" "$mode" > "$OUT.log.tmp" 2>&1; then
            echo "PASS  seed $seed  $mode"
        else
            echo "FAIL  seed $seed  $mode"
            grep -E "CHECK FAILED|RESULT FAIL|Assertion|assert|Segmentation|ERROR" "$OUT.log.tmp" | head -5 | sed 's/^/      | /'
            fails+=("$seed $mode")
        fi
    done
done
rm -f "$OUT.log.tmp"

echo
if [ ${#fails[@]} -eq 0 ]; then echo "seed sweep: all passed"; summary "All passed."; exit 0; fi
echo "seed sweep: ${#fails[@]} failure(s). Replay each with:"
summary "| seed | mode | replay |"; summary "|---|---|---|"
for f in "${fails[@]}"; do
    set -- $f
    echo "  UPLINK_SEED=$1 tools/ci/smoke-linux.sh build/linux/bin build/smoke $2"
    summary "| $1 | $2 | \`UPLINK_SEED=$1 tools/ci/smoke-linux.sh build/linux/bin build/smoke $2\` |"
done
echo "A crash that only some worlds hit is a real bug (fix the code, not the seed). A check that fails only"
echo "in some worlds means the mode depends on luck: make it force what it needs (CLAUDE.md, Tests and runs)."
exit 1
