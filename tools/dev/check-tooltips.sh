#!/usr/bin/env bash
# ReImagined: fail when an option / menu tooltip string literal is 128 characters or longer.
# Option::SetTooltip asserts at 128 (SIZE_OPTION_TOOLTIP); on Windows the assert is a modal dialog, so a too-long
# tooltip froze the smoke run at startup (Dec 2026). Linux does not compile every WIN32-only option, so lint the source.
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
python3 - <<'PY'
import re, subprocess, sys
files = subprocess.run(["git", "ls-files", "uplink/src/*.cpp", "uplink/src/*.h"], capture_output=True, text=True).stdout.split()
pat = re.compile(r'(?:SetOptionValue|CreateOption)\s*\(\s*"[^"]*"\s*,\s*[^,]+,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)')
bad = 0
for f in files:
    try: text = open(f, encoding="latin-1").read()
    except OSError: continue
    for m in pat.finditer(text):
        s = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1)))
        n = len(re.sub(r'\\.', 'x', s))
        if n >= 128:
            bad += 1
            print(f"{f}:{text.count(chr(10), 0, m.start()) + 1}: option tooltip is {n} chars (limit 127)")
sys.exit(1 if bad else 0)
PY
