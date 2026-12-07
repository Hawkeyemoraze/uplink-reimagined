# ReImagined: one-command laptop playtest (Windows 11, PowerShell 5.1 or 7).
#   tools\playtest-all.ps1 [-Minutes 10] [-SkipUpdate] [-Suite full] [-Mode name] [-Seed N] [-PlayDir ...]
# Steps: 1 pull main + refresh the play build  2 every playtest mode (tools\playtest\playtest.ps1)
#        3 the bot scenarios in tools\bot\scenarios  4 a timed bot session  5 one standard report.
# Report: <PlayDir>\playtest-results\ALL-<stamp>\REPORT.md (+ report.json); the last line printed is the verdict.
# Exit code 0 = everything passed. Bot steps need a logged-in agent (see docs/reimagined/DEVTOOLS.md); without one they
# are reported SKIP, never PASS.
param(
    [string] $PlayDir = "C:\Documents\Uplink Project\play",
    [ValidateSet("quick", "standard", "full")] [string] $Suite = "full",
    [int]    $Minutes = 10,          # length of the timed bot session
    [string] $Seed = "",
    [string] $Mode = "",             # one playtest mode instead of the suite (CI: the modes the smoke step lacks)
    [switch] $SkipUpdate,
    [switch] $SkipBot
)
$ErrorActionPreference = "Stop"
# A random world each run, but recorded in the report; replay a failure with -Seed <n>.
if (-not $Seed) { $Seed = [string](Get-Random -Minimum 1 -Maximum 1000000) }
$env:UPLINK_SEED = $Seed
$repo = Resolve-Path (Join-Path $PSScriptRoot "..")
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$root = Join-Path $PlayDir "playtest-results"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$rows = New-Object System.Collections.ArrayList
function Row($step, $status, $detail) { [void]$rows.Add([pscustomobject]@{ step = $step; status = $status; detail = $detail }); Write-Host ("{0,-28} {1,-5} {2}" -f $step, $status, $detail) }

# 1. pull main (only fast-forward; never touches local work)
if (-not $SkipUpdate) {
    $dirty = git -C $repo status --porcelain
    if ($dirty) { Row "git pull main" "SKIP" "working tree has changes" }
    else {
        git -C $repo fetch origin main 2>&1 | Out-Null
        git -C $repo checkout main 2>&1 | Out-Null
        git -C $repo merge --ff-only origin/main 2>&1 | Out-Null
        Row "git pull main" $(if ($LASTEXITCODE -eq 0) { "PASS" } else { "FAIL" }) (git -C $repo log -1 --format="%h %s")
    }
}

# 2. all playtest modes (this also refreshes the play build unless -SkipUpdate)
$pt = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $repo "tools\playtest\playtest.ps1"), "-PlayDir", $PlayDir, "-Suite", $Suite, "-NoOpen")
if ($Mode) { $pt += @("-Modes", $Mode) }
if ($SkipUpdate) { $pt += "-SkipUpdate" }
if ($Seed) { $pt += @("-Seed", $Seed) }
& powershell @pt
$ptExit = $LASTEXITCODE
$latest = $null; $res = $null
$lp = Join-Path $root "LATEST.txt"
if (Test-Path $lp) { $latest = (Get-Content $lp -Raw).Trim(); $rj = Join-Path $latest "results.json"; if (Test-Path $rj) { $res = Get-Content $rj -Raw | ConvertFrom-Json } }
if ($res) { foreach ($m in $res.modes) { Row ("mode " + $m.mode) $m.status ("{0}s exit {1}" -f $m.seconds, $m.exitCode) } }
else { Row "playtest modes" "FAIL" "no results.json (exit $ptExit)" }

# Money / heat / hacks: from the balance playtest log, if that mode ran
$stats = [ordered]@{ bugs = 0; money = "n/a"; companiesHacked = "n/a"; peakHeat = "n/a"; realPlay = "n/a"; shortcut = "n/a" }
if ($res) { $stats.bugs = @($res.modes | Where-Object { $_.status -ne "PASS" }).Count }
if ($latest) {
    $pl = Join-Path $latest "playtest\playtest.log"
    if (Test-Path $pl) {
        $lines = Get-Content $pl
        $bal = $lines | ForEach-Object { if ($_ -match 'balance (-?\d+)') { [int]$Matches[1] } }
        $feds = $lines | ForEach-Object { if ($_ -match 'feds (\d+)') { [int]$Matches[1] } }
        $hacks = $lines | ForEach-Object { if ($_ -match 'hacks? (\d+)') { [int]$Matches[1] } }
        if ($bal) { $stats.money = "{0} (last month)" -f ($bal | Select-Object -Last 1) }
        if ($feds) { $stats.peakHeat = ($feds | Measure-Object -Maximum).Maximum }
        if ($hacks) { $stats.companiesHacked = ($hacks | Measure-Object -Sum).Sum }
    }
}

# 3 + 4. bot scenarios and the timed session (tools\bot\session.ps1 owns the game process)
if ($SkipBot) { Row "bot scenarios" "SKIP" "-SkipBot" }
else {
    $botOut = Join-Path $root "ALL-$stamp-bot"
    $env:RI_PLAYTEST_MINUTES = $Minutes
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $repo "tools\bot\session.ps1") -PlayDir $PlayDir -OutDir $botOut -Minutes $Minutes
    $bj = Join-Path $botOut "bot-results.json"
    if (Test-Path $bj) {
        $b = Get-Content $bj -Raw | ConvertFrom-Json
        foreach ($s in $b.steps) { Row ("bot " + $s.name) $s.status $s.detail }
        if ($b.stats) {
            if ($b.stats.balance -ne $null) { $stats.money = [pscustomobject]@{ start = $b.stats.startBalance; spent = $b.stats.spent; earned = $b.stats.earned; end = $b.stats.balance } }
            if ($b.stats.peakHeat -ne $null) { $stats.peakHeat = $b.stats.peakHeat }
            if ($b.stats.hacked -ne $null) { $stats.companiesHacked = $b.stats.hacked }
            if ($b.stats.realPlay) { $stats.realPlay = "$($b.stats.realPlay.attempts) attempts: $($b.stats.realPlay.paid) paid ($($b.stats.realPlay.earned) credits), $($b.stats.realPlay.traced) traced, $($b.stats.realPlay.bailed) bailed, $($b.stats.realPlay.failed) failed" }
            if ($b.stats.shortcut) { $stats.shortcut = "$($b.stats.shortcut.jobs) jobs, $($b.stats.shortcut.earned) credits (no cracking, no trace)" }
        }
    } else { Row "bot session" "FAIL" "no bot-results.json" }
}

# 5. report
$fail = @($rows | Where-Object { $_.status -eq "FAIL" -or $_.status -eq "WARN" }).Count
$out = Join-Path $root "ALL-$stamp"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$md = New-Object System.Text.StringBuilder
[void]$md.AppendLine("# Playtest report $stamp")
[void]$md.AppendLine("")
if ($Seed) { [void]$md.AppendLine("World seed: $Seed (reproduce with -Seed $Seed)"); [void]$md.AppendLine("") }
[void]$md.AppendLine("Verdict: **$(if ($fail) { 'FAIL' } else { 'PASS' })** ($fail failing or warning steps)")
[void]$md.AppendLine("")
[void]$md.AppendLine("- Bugs (modes not PASS): $($stats.bugs)")
if ($stats.money -is [string]) { [void]$md.AppendLine("- Credits: $($stats.money)") }
else {
    [void]$md.AppendLine("- Credits at start: $($stats.money.start)")
    [void]$md.AppendLine("- Spent (tools, hardware, fees; exact, from the bot ledger): $($stats.money.spent)")
    [void]$md.AppendLine("- Earned (jobs and other income; exact, from the bot ledger): $($stats.money.earned)")
    [void]$md.AppendLine("- Credits at end: $($stats.money.end)")
}
[void]$md.AppendLine("- Companies hacked: $($stats.companiesHacked)")
[void]$md.AppendLine("- Peak heat: $($stats.peakHeat)")
[void]$md.AppendLine("- Real play (real screens, tools and trace): $($stats.realPlay)")
[void]$md.AppendLine("- Shortcut jobs: $($stats.shortcut)")
[void]$md.AppendLine("")
[void]$md.AppendLine("| Step | Result | Detail |")
[void]$md.AppendLine("|---|---|---|")
foreach ($r in $rows) { [void]$md.AppendLine("| $($r.step) | $($r.status) | $($r.detail) |") }
if ($latest) { [void]$md.AppendLine(""); [void]$md.AppendLine("Mode report with screenshots: $latest\report.html") }
Set-Content -Encoding UTF8 (Join-Path $out "REPORT.md") $md.ToString()
[pscustomobject]@{ stamp = $stamp; stats = $stats; steps = $rows } | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 (Join-Path $out "report.json")
Write-Host ""
Write-Host "PLAYTEST-ALL: $(if ($fail) { 'FAIL' } else { 'PASS' })  report: $out\REPORT.md"
exit $(if ($fail) { 1 } else { 0 })
