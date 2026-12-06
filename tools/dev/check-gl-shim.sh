#!/usr/bin/env bash
# ReImagined (render overhaul): every GL call the game makes must go through the ri_* shim
# (lib/gucci/ri_gl.h), or it does nothing under the native Direct3D 11 renderer (there is no GL
# context). Lists GL/GLU functions called from game code that the shim does not cover.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
covered=$( { grep -oE '^#define (gl|glu)[A-Za-z0-9]+' lib/gucci/ri_gl.h lib/gucci/gucci_pixel.h | awk '{print $2}'; } | sort -u )
used=$(grep -rhoE '\b(gl|glu)[A-Z][A-Za-z0-9]*[[:space:]]*\(' uplink/src lib/vanbakel lib/gucci/image.cpp \
         --include=*.cpp --include=*.h | sed -E 's/[[:space:]]*\($//' | sort -u)
# Not GL: names that only look like it, and calls made before/without the renderer on purpose
allow='^(glutBitmapCharacter|gluGetString|gluScaleImage|gluErrorString)$'
missing=$(comm -23 <(echo "$used") <(echo "$covered") | grep -vE "$allow" || true)
if [ -n "$missing" ]; then
    echo "GL calls not covered by lib/gucci/ri_gl.h (add them there, see docs/reimagined/RENDERER.md):"
    echo "$missing" | sed 's/^/  /'
    exit 1
fi
echo "GL shim: all $(echo "$used" | wc -l) GL functions used by the game are covered"
