#!/usr/bin/env bash
# ReImagined: regenerate tests/reimagined/uiqa/known.txt from UI QA runs (docs/reimagined/UIQA.md).
#
#   tools/dev/uiqa-known.sh RUN_DIR...        each RUN_DIR holds uitour/ and uiinteract/ with uiqa-findings.txt
#
# Lists every severity 1-2 finding of the given runs as "view|rule|button" (digits as #). Run it only to ACCEPT findings
# that are tracked elsewhere (the defect report names the owner); the list should shrink as fixes land, so a thread that
# fixes a defect deletes its lines (or regenerates this file from clean runs). Never add a line to hide a new regression.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
OUT=tests/reimagined/uiqa/known.txt
{
    echo "# Known UI QA findings (severity 1-2) that are tracked in docs/reimagined/UIQA_REPORT.md. view|rule|button, digits as #."
    echo "# A new finding that is not listed fails the uitour / uiinteract smoke modes. Delete a line when its defect is fixed."
    for d in "$@"; do
        for m in uitour uiinteract; do
            f="$d/$m/uiqa-findings.txt"
            [ -f "$f" ] || continue
            awk -F' \\| ' 'NR>2 && ($1 ~ /^S1/ || $1 ~ /^S2/) {print $2 "|" $3 "|" $4}' "$f" | sed -E 's/[0-9]/#/g'
        done
    done | sort -u
} > "$OUT"
echo "$(grep -vc '^#' "$OUT") known finding(s) written to $OUT"
