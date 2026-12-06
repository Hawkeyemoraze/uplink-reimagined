#!/usr/bin/env bash
# ReImagined (render overhaul): check the batching renderer against plain OpenGL.
#
#   tools/ci/renderer-compare.sh [BIN_DIR] [GL_SMOKE_DIR] [BATCH_DIR] [MODES...]
#
# On Windows the game draws through a recorder that emulates OpenGL and hands batches of
# triangles to Direct3D 11 (docs/reimagined/RENDERER.md). The same recorder can draw through
# OpenGL (UPLINK_RENDERER=batch), so this runs the given smoke modes that way and compares every
# screenshot with the plain OpenGL run of the same modes (GL_SMOKE_DIR, from smoke-linux.sh).
# A shot fails when more than RENDER_TOLERANCE (default 1.5) percent of pixels differ by more than
# 8%; animated bits (the map dot, blinking banners) stay well under that.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
BIN=${1:-build/linux/bin}; GL=${2:-build/smoke}; OUT=${3:-build/smoke-batch}
shift 3 2>/dev/null || shift $#
MODES=("$@"); [ ${#MODES[@]} -eq 0 ] && MODES=(menu zephyr hardware ui)
TOL=${RENDER_TOLERANCE:-1.5}
command -v compare >/dev/null || { echo "ImageMagick (compare) is needed"; exit 3; }
summary() { [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$*" >> "$GITHUB_STEP_SUMMARY"; return 0; }
summary "### Batching renderer vs OpenGL"
UPLINK_RENDERER=batch tools/ci/smoke-linux.sh "$BIN" "$OUT" "${MODES[@]}" || { echo "smoke failed under the batching renderer"; summary "- ❌ smoke failed under UPLINK_RENDERER=batch"; exit 1; }
grep -h "batching renderer on" "$OUT"/*/debug.log | head -1 || { echo "the batching renderer did not start"; exit 1; }
bad=0; n=0
mkdir -p "$OUT/diff"
for mode in "${MODES[@]}"; do
    for cur in "$OUT/$mode"/*.png; do
        [ -f "$cur" ] || continue
        name=$(basename "$cur" .png); ref="$GL/$mode/$name.png"
        [ -f "$ref" ] || { echo "no OpenGL shot for $mode/$name"; continue; }
        n=$((n+1))
        px=$(compare -metric AE -fuzz 8% "$ref" "$cur" "$OUT/diff/$mode-$name-mask.png" 2>&1 | grep -oE '^[0-9.e+]+' | head -1)
        px=${px:-999999999}
        total=$(identify -format '%[fx:w*h]' "$ref")
        pct=$(awk -v p="$px" -v t="$total" 'BEGIN{printf "%.2f", 100*p/t}')
        if awk -v p="$pct" -v t="$TOL" 'BEGIN{exit !(p>t)}'; then
            convert "$ref" "$cur" "$OUT/diff/$mode-$name-mask.png" +append "$OUT/diff/$mode-$name-diff.png"
            echo "DIFF  $mode/$name: $pct%"; summary "- ❌ \`$mode/$name\`: $pct% differs"; bad=1
        else
            rm -f "$OUT/diff/$mode-$name-mask.png"; echo "same  $mode/$name ($pct%)"
        fi
    done
done
summary "- $n shots compared"
echo "$n shots compared"; exit $bad
