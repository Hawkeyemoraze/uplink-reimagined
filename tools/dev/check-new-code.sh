#!/usr/bin/env bash
# ReImagined: lint for the code patterns behind most bug-fix PRs (docs/reimagined/BUG_PATTERNS.md).
#
#   tools/dev/check-new-code.sh            # lines added since the merge base with origin/main
#   tools/dev/check-new-code.sh <base>     # lines added since <base> (a commit, tag or branch)
#   tools/dev/check-new-code.sh --all      # every line of new-code files (report only, exit 0)
#
# Only ADDED lines are checked, so the 2001-era code is never flagged unless you touch it. A line that
# really needs a flagged pattern can carry `// lint-ok: <reason>` (or `# lint-ok: <reason>` in scripts).
# Exit 0 clean, 1 findings. CI runs it on every pull request (.github/workflows/checks.yml).
set -uo pipefail
cd "$(git rev-parse --show-toplevel)" || exit 2

ALL=0; BASE=""
case "${1:-}" in
    --all) ALL=1 ;;
    "") BASE=$(git merge-base HEAD origin/main 2>/dev/null || git merge-base HEAD main 2>/dev/null) || { echo "no origin/main to compare against; pass a base"; exit 2; } ;;
    *) BASE=$1 ;;
esac

tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
# "<file>\t<line>\t<text>" for every added line
if [ $ALL = 1 ]; then
    git ls-files | while read -r f; do [ -f "$f" ] && grep -nI '' "$f" 2>/dev/null | sed "s|^|$f\t|; s|:|\t|"; done > "$tmp/added"
else
    # Lines that were only moved (the same text is also removed somewhere in this diff, e.g. a file split) are not new code.
    git diff -U0 --no-color "$BASE" -- . > "$tmp/diff"
    awk '
        /^--- / || /^\+\+\+ / { next }
        /^-/ { t = substr($0, 2); sub(/\r$/, "", t); gsub(/^[ \t]+|[ \t]+$/, "", t); if (t != "") removed[t] = 1 }
        END { for (t in removed) print t }
    ' "$tmp/diff" > "$tmp/removed"
    awk -v removedfile="$tmp/removed" '
        BEGIN { while ((getline r < removedfile) > 0) removed[r] = 1 }
        /^\+\+\+ b\//  { file = substr($0, 7); next }
        /^\+\+\+ /     { file = ""; next }
        /^@@/          { split($3, a, ","); line = substr(a[1], 2) + 0; next }
        /^\+/ && file != "" {
            t = substr($0, 2); k = t; sub(/\r$/, "", k); gsub(/^[ \t]+|[ \t]+$/, "", k)
            if (!(k in removed)) printf "%s\t%d\t%s\n", file, line, t
            line++
        }
    ' "$tmp/diff" > "$tmp/added"
fi

found=0
# report <id> <file-regex> <line-regex> <message>
report () {
    local id=$1 files=$2 pat=$3 msg=$4 hits
    hits=$(F="$files" P="$pat" perl -ne '
        chomp; my ($f, $n, $t) = split /\t/, $_, 3; next unless defined $t;
        next unless $f =~ /$ENV{F}/; next if $t =~ /lint-ok/;
        if ($t =~ /$ENV{P}/) { $t =~ s/^\s+//; printf "  %s:%s: %s\n", $f, $n, substr($t, 0, 140) }' "$tmp/added")
    [ -z "$hits" ] && return
    found=1
    echo "== $id: $msg"
    echo "$hits" | head -20
    local n; n=$(echo "$hits" | wc -l); [ "$n" -gt 20 ] && echo "  ... and $((n - 20)) more"
}

NEW='^(uplink/src/reimagined/|tests/|godot/src/)'      # code we write (not the original engine)
CODE='\.(cpp|h|hpp|c)$'
ANYCODE="$CODE"

# 1. Leftover merge conflict markers (PR 196 shipped some in a test; PR 127 a duplicate after a rebase).
report conflict-marker '.' '^(<{7}|>{7})( |\r?$)' \
    "merge conflict marker left in the file"
report conflict-marker "$CODE|\.(ps1|sh|json|cmake|txt|yml)$" '^={7}\r?$' \
    "merge conflict marker left in the file"

# 2. Text that does not fit a fixed buffer crashed or was cut (PRs 46, 164, 194-197, 200, 118, 138).
report unsafe-copy "$NEW.*$CODE" '\b(strcpy|strcat|sprintf|vsprintf|gets)\s*\(' \
    "unbounded C string copy: use std::string, snprintf, or UplinkStrncpy/UplinkSafeStrcpy"
report raw-strncpy "$NEW.*$CODE" '(?<![A-Za-z_])strncpy\s*\(' \
    "strncpy does not terminate and cuts UTF-8 mid-character: use UplinkStrncpy"
report length-assert "${ANYCODE}" 'UplinkAssert\s*\(\s*strlen' \
    "a length assert crashes on long or translated text: cut it (UplinkStrncpy) or warn (UplinkTextFits)"
report fixed-text-field "$NEW.*\.(h|hpp)$" '^\s*(static\s+)?char\s+[A-Za-z_]\w*\s*\[\s*([0-9]+|SIZE_\w+)\s*\]\s*;' \
    "new fixed-size char[] field in a header: use std::string (UtArg cut names at 31 bytes, PR 196)"

# 3. Windows-only failures: code only ever compiled on Linux before CI (PRs 3, 64, 108, 122, 131, 146, 183, 201).
report posix-only "$NEW.*$CODE" '\b(strcasecmp|strncasecmp|strtok_r|usleep|gettimeofday|realpath|getpid)\s*\(' \
    "POSIX-only call: MSVC has no such function; use a portable helper or guard it with #ifdef _WIN32"
report posix-header "$NEW.*$CODE" '^\s*#\s*include\s*<(strings|unistd|dirent|sys/time|sys/mman|pthread|dlfcn)\.h>' \
    "POSIX-only header: guard it with #ifndef _WIN32 (and add // lint-ok once guarded)"

# 4. Random-world crashes: an assert on a random lookup that can legitimately be empty (PRs 51/55, 140, 141, 149).
hits=$(perl -ne '
    chomp; my ($f, $n, $t) = split /\t/, $_, 3; next unless defined $t && $f =~ /\.(cpp|h)$/;
    if ($t =~ /(\w+)\s*=\s*[^;]*\b(GetRandom\w*|GetRandomAccount|GetContact\w*)\s*\(/) { $pick{"$f $1"} = $n; next }
    if ($t =~ /UplinkAssert\s*\(\s*(\w+)\s*\)/ && $t !~ /lint-ok/) {
        my $at = $pick{"$f $1"}; printf "  %s:%s: %s\n", $f, $n, "UplinkAssert ($1) on a random pick from line $at" if defined $at && $n - $at <= 4 }' "$tmp/added")
if [ -n "$hits" ]; then
    found=1
    echo "== random-assert: assert on a random pick: some worlds have none; return no mission or pick again instead"
    echo "$hits" | head -20
fi

# 5. PowerShell that only failed on the laptop (PRs 62, 145, 151, 176).
hits=$(perl -ne '
    chomp; my ($f, $n, $t) = split /\t/, $_, 3; next unless defined $t && $f =~ /\.ps1$/ && $t =~ /ValueFromRemainingArguments/;
    next if $seen{$f}++; open my $h, "<", $f or next; local $/; my $all = <$h>;
    printf "  %s:%s: %s\n", $f, $n, "collects remaining arguments but positional binding is on" unless $all =~ /PositionalBinding\s*=\s*\$false/i' "$tmp/added")
if [ -n "$hits" ]; then
    found=1
    echo "== ps-positional: a script that collects its remaining words needs [CmdletBinding(PositionalBinding = \$false)], or the first word binds to another parameter (bot.ps1, PR 151)"
    echo "$hits"
fi

if [ $found = 0 ]; then echo "check-new-code: clean"; exit 0; fi
echo
echo "See docs/reimagined/BUG_PATTERNS.md for why each rule exists. Mark a deliberate use with lint-ok: <reason>."
[ $ALL = 1 ] && exit 0
exit 1
