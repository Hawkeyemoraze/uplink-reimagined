#!/usr/bin/env bash
# ReImagined: CI flake triage for one pull request (uses only `gh api`).
#
#   tools/ci/triage.sh <pr-number> [--rerun] [repo]
#
# For every failed check run on the PR head: fetch the job log, pull out the failing smoke modes and the first
# error lines, decide whether the failure is IN the PR (a failing mode's owning paths, from triage-areas.txt,
# overlap the PR's changed files, or the log names a changed file) or ELSEWHERE (likely flake / another system),
# and say who owns it. With --rerun, ELSEWHERE failures are re-run once (rerun-failed-jobs); a failure that
# repeats after the re-run is real and goes to its owning area. Exit: 0 nothing failed, 1 in this PR, 2 elsewhere.
set -uo pipefail
PR=${1:?usage: triage.sh <pr> [--rerun] [repo]}; RERUN=0; REPO=hawkeyemoraze/uplink-reimagined
for a in "${@:2}"; do case "$a" in --rerun) RERUN=1;; *) REPO=$a;; esac; done
AREAS="$(dirname "${BASH_SOURCE[0]}")/triage-areas.txt"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

sha=$(gh api "repos/$REPO/pulls/$PR" --jq .head.sha) || exit 3
gh api --paginate "repos/$REPO/pulls/$PR/files?per_page=100" --jq '.[].filename' > "$tmp/changed"
gh api "repos/$REPO/commits/$sha/check-runs?per_page=100" --jq '.check_runs[] | select(.conclusion=="failure" or .conclusion=="timed_out") | "\(.id)\t\(.name)\t\(.details_url)"' > "$tmp/failed"
if [ ! -s "$tmp/failed" ]; then echo "No failed checks on $sha (pending checks are not looked at)."; exit 0; fi
echo "PR #$PR head ${sha:0:8}: $(wc -l < "$tmp/changed") changed files"

mine=0; other=0; rerunable=""
while IFS=$'\t' read -r id name url; do
    echo; echo "== $name (job $id)"
    gh api "repos/$REPO/actions/jobs/$id/logs" > "$tmp/log" 2>/dev/null || { echo "  (log unavailable)"; other=1; continue; }
    modes=$(grep -oE "Smoke test [a-z0-9_]+ failed|FAIL +[a-z0-9_]+ \(|smoke test: [a-z0-9_]+" "$tmp/log" | grep -iE "failed|FAIL" | grep -oE "[a-z0-9_]+( failed| \()" | sed -E 's/ failed| \(//' | sort -u)
    grep -E "error|FAILED|CHECK FAILED|RESULT FAIL|Segmentation|assert" "$tmp/log" | head -8 | sed 's/^/  | /'
    [ -n "$modes" ] && echo "  failing smoke modes: $(echo $modes)"
    verdict=other; owner="unknown (not in triage-areas.txt)"
    # does the log name a file the PR changed?
    while read -r f; do [ -n "$f" ] && grep -qF "$f" "$tmp/log" && { verdict=mine; owner="PR file $f"; break; }; done < "$tmp/changed"
    for m in $modes; do
        line=$(grep -E "^$m\|" "$AREAS" | head -1)
        if [ -n "$line" ]; then
            prefixes=$(echo "$line" | cut -d'|' -f2); area=$(echo "$line" | cut -d'|' -f3); owner="$area"
            for p in $prefixes; do grep -q "^$p" "$tmp/changed" && { verdict=mine; owner="$area (PR touches $p)"; }; done
        fi
    done
    # build errors are always the PR's (the base builds)
    grep -qE "error C[0-9]+|error: |undefined reference" "$tmp/log" && [ "$verdict" = other ] && grep -q "" "$tmp/changed" && { verdict=mine; owner="build error: check the PR's files"; }
    if [ $verdict = mine ]; then echo "  VERDICT: in this PR -> $owner"; mine=1
    else echo "  VERDICT: elsewhere (flake or another system) -> owner: $owner"; other=1; rerunable="$rerunable $url"; fi
done < "$tmp/failed"

if [ $other = 1 ] && [ $mine = 0 ]; then
    if [ $RERUN = 1 ]; then
        run=$(gh api "repos/$REPO/commits/$sha/check-runs?per_page=100" --jq '[.check_runs[]|select(.conclusion=="failure" and .app.slug=="github-actions")][0].details_url' | grep -oE 'actions/runs/[0-9]+' | grep -oE '[0-9]+')
        if [ -n "$run" ]; then gh api -X POST "repos/$REPO/actions/runs/$run/rerun-failed-jobs" && echo "Re-ran failed jobs of run $run once. If they fail again, report it to the owning area above."; fi
    else echo; echo "Re-run once with: tools/ci/triage.sh $PR --rerun"; fi
fi
[ $mine = 1 ] && exit 1; [ $other = 1 ] && exit 2; exit 0
