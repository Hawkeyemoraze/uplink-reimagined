#!/usr/bin/env bash
# ReImagined: a pull request that changes a screenshot baseline must have its review logged
# (tests/reimagined/screenshots/REVIEW.md, written by `screenshot-diff.sh --update --reviewed "<what you saw>"`).
# Usage: tools/ci/check-baseline-review.sh [BASE_REF]   (default origin/main)
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
BASE=${1:-origin/main}
LOG=tests/reimagined/screenshots/REVIEW.md
bad=0; n=0
while read -r status file; do
    case "$status" in D*) continue;; esac
    case "$file" in tests/reimagined/screenshots/*.png) ;; *) continue;; esac
    n=$((n+1))
    h=$(sha256sum "$file" | cut -c1-12)
    if ! grep -q "| $h |" "$LOG" 2>/dev/null; then
        echo "::error file=$file::baseline changed without a logged review ($h not in $LOG). View the image, then run: tools/ci/screenshot-diff.sh --update --reviewed \"<what you saw>\""
        bad=1
    fi
done < <(git diff --name-status "$(git merge-base "$BASE" HEAD)" HEAD -- tests/reimagined/screenshots)
echo "$n changed baseline(s) checked"; exit $bad
