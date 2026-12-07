#!/usr/bin/env bash
# ReImagined: screenshot diff for key screens (Linux smoke output vs committed baselines).
#
#   tools/ci/screenshot-diff.sh [SMOKE_DIR] [DIFF_DIR]          compare (exit 1 on a difference over tolerance)
#   tools/ci/screenshot-diff.sh --update --reviewed "<what you saw>" [SMOKE_DIR]
#                                                               copy current shots over the baselines. A person (or Claude)
#                                                               must have LOOKED at every new shot first: the note says what they
#                                                               saw, and is logged with each image's hash in
#                                                               tests/reimagined/screenshots/REVIEW.md (CI checks that log).
#
# Shots come from `tools/ci/smoke-linux.sh build/linux/bin build/smoke menu zephyr hardware` (PNG, 1024x768 Xvfb).
# The key screens are listed in tools/ci/screenshot-keys.txt as <mode>/<name>. Baselines live in
# tests/reimagined/screenshots/<mode>/<name>.png. A shot differs when more than SHOT_TOLERANCE (default 1.5)
# percent of pixels differ by more than 8% (SHOT_FUZZ) in a channel, so text anti-aliasing noise is ignored but a
# colour change of a toolbar is not. Diff images (baseline | now | red highlight) go to DIFF_DIR for upload.
# A missing baseline is reported but does not fail; an intended UI change is accepted with --update and committed.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
UPDATE=0; REVIEWED=""
if [ "${1:-}" = "--update" ]; then
    UPDATE=1; shift
    if [ "${1:-}" = "--reviewed" ] && [ -n "${2:-}" ]; then REVIEWED=$2; shift 2; fi
    if [ -z "$REVIEWED" ]; then
        echo "--update needs --reviewed \"<what you saw>\": open every new shot, judge it, and say what you saw (docs/reimagined/UIQA.md)." >&2
        exit 4
    fi
fi
SMOKE=${1:-build/smoke}; DIFF=${2:-build/screenshot-diff}
BASE=tests/reimagined/screenshots
TOL=${SHOT_TOLERANCE:-1.5}; FUZZ=${SHOT_FUZZ:-8}
command -v compare >/dev/null || { echo "ImageMagick (compare) is needed"; exit 3; }
mkdir -p "$DIFF"
summary() { [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$*" >> "$GITHUB_STEP_SUMMARY"; return 0; }
summary "### Screenshot diff"
bad=0; n=0
while read -r key; do
    case "$key" in ''|\#*) continue;; esac
    mode=${key%%/*}; name=${key#*/}
    cur="$SMOKE/$mode/$name.png"; ref="$BASE/$mode/$name.png"
    if [ ! -f "$cur" ]; then echo "MISSING shot $key ($cur): did the $mode smoke mode run?"; summary "- ⚠️ \`$key\`: no shot"; bad=1; continue; fi
    if [ $UPDATE = 1 ]; then
        mkdir -p "$BASE/$mode"; cp "$cur" "$ref"; echo "updated $ref"
        printf -- '- %s | %s | %s | %s\n' "$(date -u +%Y-%m-%d)" "$key" "$(sha256sum "$ref" | cut -c1-12)" "$REVIEWED" >> "$BASE/REVIEW.md"
        continue
    fi
    if [ ! -f "$ref" ]; then echo "NOBASE $key (run --update and commit)"; summary "- ⚠️ \`$key\`: no baseline"; continue; fi
    n=$((n+1))
    # AE with fuzz = number of differing pixels
    px=$(compare -metric AE -fuzz "$FUZZ%" "$ref" "$cur" "$DIFF/${mode}-${name}-mask.png" 2>&1 | grep -oE '^[0-9.e+]+' | head -1)
    px=${px:-999999999}
    total=$(identify -format '%[fx:w*h]' "$ref")
    pct=$(awk -v p="$px" -v t="$total" 'BEGIN{printf "%.2f", 100*p/t}')
    if awk -v p="$pct" -v t="$TOL" 'BEGIN{exit !(p>t)}'; then
        convert "$ref" "$cur" "$DIFF/${mode}-${name}-mask.png" +append "$DIFF/${mode}-${name}-diff.png"
        echo "DIFF  $key: $pct% of pixels changed (tolerance $TOL%)"; summary "- ❌ \`$key\`: $pct% changed"; bad=1
    else
        rm -f "$DIFF/${mode}-${name}-mask.png"; echo "same  $key ($pct%)"; summary "- ✅ \`$key\`: $pct%"
    fi
done < tools/ci/screenshot-keys.txt
[ $UPDATE = 1 ] && exit 0
echo "$n compared; diffs in $DIFF"; exit $bad
