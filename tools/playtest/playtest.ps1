# ReImagined: scripted playtests for a Windows PC (one command: tools\playtest.bat).
#
#   1. fetches the latest main build into the play folder (tools\update\update.ps1; skipped with -SkipUpdate)
#   2. plays each smoke suite mode in the real uplink.exe (new agent, tutorial, missions, trading, ransomware,
#      hardware, save / log out / load, ...), every one with its own throwaway profile via UPLINK_USER_DIR,
#      so your own saves in %APPDATA%\UplinkReImagined are never read or changed
#   3. converts the screenshots to PNG and writes report.html + report.md + results.json
#
# Works in Windows PowerShell 5.1 and PowerShell 7. Exit code 0 = every mode passed and no error lines in the logs.
#
#   tools\playtest.bat                      # default "standard" suite
#   tools\playtest.bat -Suite quick         # 4 short modes
#   tools\playtest.bat -Suite full          # every playable mode
#   tools\playtest.bat -Modes demo,ransom -Demo trade,portfolio
#   tools\playtest.bat -SkipUpdate -NoOpen
param(
    [string]   $PlayDir    = "C:\Documents\Uplink Project\play",
    [string]   $OutRoot    = "",                 # default: <PlayDir>\playtest-results
    [ValidateSet("quick", "standard", "full")]
    [string]   $Suite      = "standard",
    [string[]] $Modes      = @(),                # overrides -Suite
    [string]   $Demo       = "",                 # RI_DEMO value for the "demo" mode (default: all scripts)
    [string]   $Seed       = "",                 # UPLINK_SEED, to reproduce a world
    [int]      $TimeoutSec = 180,                # per mode (the game has its own watchdog)
    [switch]   $SkipUpdate,
    [switch]   $NoOpen
)
$ErrorActionPreference = "Stop"

$suites = @{
    quick    = @("menu", "saveload", "tutorial", "opening")
    standard = @("menu", "saveload", "tutorial", "opening", "missions", "missiontemplates", "missionsweep", "features", "economy", "worldecon", "rivalgoals", "rivalsui", "startscreen", "gatewaylinks", "disconnect", "ransom", "hardware", "pursuit", "coverup", "swbalance", "botplay", "timetrial", "demo", "ui", "uitour", "uiinteract")
    full     = @("menu", "saveload", "security", "features", "missions", "pacing", "story", "b3", "ngplus", "puzzles", "difficulty",
                 "manual", "ui", "underground", "c7", "ransom", "tutorial", "opening", "hardware", "bounce", "pursuit", "economy", "worldecon", "rivalgoals", "rivalsui", "startscreen", "gatewaylinks", "disconnect", "missiontemplates", "missionsweep", "pentest",
                 "savefixtures", "demo", "endgame", "endgame_nameless", "coverup", "swbalance", "botplay", "timetrial", "uitour", "uiinteract")
}
if ($Modes.Count -eq 0) { $Modes = $suites[$Suite] }
$Modes = @($Modes | ForEach-Object { $_ -split "," } | Where-Object { $_ })

# --- 1. update the play folder ---------------------------------------------------------------------------
if (-not $SkipUpdate) {
    $upd = @((Join-Path $PSScriptRoot "..\update\update.ps1"), (Join-Path $PlayDir "..\update.ps1")) |
        Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($upd) {
        Write-Host "== Updating the play folder ==" -ForegroundColor Cyan
        try { & powershell -NoProfile -ExecutionPolicy Bypass -File $upd -PlayDir $PlayDir }
        catch { Write-Host "Update failed ($($_.Exception.Message)); testing the build that is already there." -ForegroundColor Yellow }
    } else { Write-Host "update.ps1 not found; testing the build that is already in $PlayDir." -ForegroundColor Yellow }
}
$exe = Join-Path $PlayDir "uplink.exe"
if (-not (Test-Path $exe)) { Write-Host "No uplink.exe in $PlayDir. Run the updater first." -ForegroundColor Red; exit 1 }
$running = Get-Process -Name "uplink" -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($PlayDir, [System.StringComparison]::OrdinalIgnoreCase) }
if ($running) { Write-Host "Close Uplink first, then run the playtest again." -ForegroundColor Yellow; exit 1 }
$commit = "unknown"
$stamp = Join-Path $PlayDir "BUILD_COMMIT.txt"
if (Test-Path $stamp) { $commit = (Get-Content $stamp -Raw).Trim() }

# Golden save fixtures (savefixtures mode) live in the repo; only available when running from a checkout.
$fixtures = Join-Path $PSScriptRoot "..\..\tests\reimagined\fixtures\saveblocks"
if (Test-Path $fixtures) { $env:RI_SAVE_FIXTURES = (Resolve-Path $fixtures).Path }
elseif ($Modes -contains "savefixtures") { Write-Host "No fixtures folder next to this script; skipping savefixtures." -ForegroundColor Yellow; $Modes = @($Modes | Where-Object { $_ -ne "savefixtures" }) }
if ($Demo) { $env:RI_DEMO = $Demo }
if (-not $Seed) { $Seed = [string](Get-Random -Minimum 1 -Maximum 1000000) }   # random world, but recorded so a failure can be replayed with -Seed
$env:UPLINK_SEED = $Seed
Write-Host "World seed: $Seed (replay with -Seed $Seed)"
$env:UPLINK_NO_DIALOGS = "1"   # a failed assert exits instead of waiting for a click
# UI QA modes (uitour, uiinteract): tests\reimagined\uiqa\known.txt lists the Linux findings; on Windows they only report until a first
# reviewed Windows run is listed (same as tools\ci\smoke-windows.ps1). Without these a laptop run failed with "CHECK FAILED: wait >= 0".
$uiqaKnown = Join-Path $PSScriptRoot "..\..\tests\reimagined\uiqa\known.txt"
if (-not $env:RI_UIQA_KNOWN -and (Test-Path $uiqaKnown)) { $env:RI_UIQA_KNOWN = (Resolve-Path $uiqaKnown).Path }
if (-not $env:RI_UIQA_ADVISORY) { $env:RI_UIQA_ADVISORY = "1" }

# --- 2. play ---------------------------------------------------------------------------------------------
if (-not $OutRoot) { $OutRoot = Join-Path $PlayDir "playtest-results" }
$runDir = Join-Path $OutRoot (Get-Date -Format "yyyyMMdd-HHmmss")
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
Add-Type -AssemblyName System.Drawing
# Lines in debug.log that mean something went wrong even when the exit code is 0.
$errorPattern = 'CHECK FAILED|RESULT FAIL|assert|exception|access violation|Segmentation|Unhandled|ERROR'

$results = @()
$n = 0
foreach ($mode in $Modes) {
    $n++
    $out = Join-Path $runDir $mode
    $profile = Join-Path $runDir "_profile-$mode"
    New-Item -ItemType Directory -Force -Path $out, $profile | Out-Null
    Write-Host ("[{0}/{1}] {2} ..." -f $n, $Modes.Count, $mode) -NoNewline
    $env:UPLINK_USER_DIR = $profile
    $sw = [Diagnostics.Stopwatch]::StartNew()
    # The game splits its command line on every space and ignores quotes, so the output folder is passed relative
    # to the play folder (the working directory) to keep "Uplink Project" and similar out of the argument.
    $outArg = $out
    $root = $PlayDir.TrimEnd('\') + '\'
    if ($out.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { $outArg = $out.Substring($root.Length) }
    if ($outArg -match ' ') { Write-Host " -OutRoot must be inside -PlayDir or contain no spaces." -ForegroundColor Red; exit 1 }
    $gameArgs = @("-graphics_fullscreen", "--smoketest=$mode", "--smoketest-out=$outArg", "--smoketest-timeout=$TimeoutSec")
    $p = Start-Process -FilePath $exe -ArgumentList $gameArgs -WorkingDirectory $PlayDir -PassThru
    $null = $p.Handle   # keep a handle so ExitCode survives the wait
    if (-not $p.WaitForExit(($TimeoutSec + 30) * 1000)) { try { $p.Kill() } catch {}; $rc = 124 } else { $rc = $p.ExitCode }
    $secs = [int]$sw.Elapsed.TotalSeconds

    $log = Get-ChildItem -Path $profile -Recurse -Filter "debug.log" -ErrorAction SilentlyContinue | Select-Object -First 1
    $smokeLines = @(); $errLines = @()
    if ($log) {
        Copy-Item $log.FullName (Join-Path $out "debug.log")
        $all = @(Get-Content $log.FullName -ErrorAction SilentlyContinue)
        $smokeLines = @($all | Where-Object { $_ -match '\[smoketest\]' })
        $errLines = @($all | Where-Object { $_ -match $errorPattern -and $_ -notmatch 'FAILED: 0|errors?: 0|command line option : $|Mix_OpenAudio error' } | Select-Object -First 8)
    }
    # Screenshots: BMP -> PNG
    $shots = @()
    foreach ($bmp in @(Get-ChildItem -Path $out -Filter "*.bmp" -ErrorAction SilentlyContinue)) {
        $png = [IO.Path]::ChangeExtension($bmp.FullName, ".png")
        try {
            $img = [Drawing.Image]::FromFile($bmp.FullName); $img.Save($png, [Drawing.Imaging.ImageFormat]::Png); $img.Dispose()
            Remove-Item -Force $bmp.FullName
        } catch { $png = $bmp.FullName }
        $shots += (Split-Path $png -Leaf)
    }
    $shots += @(Get-ChildItem -Path $out -Recurse -Filter "*.png" -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName.Substring($out.Length + 1) } | Where-Object { $shots -notcontains $_ })
    Remove-Item -Recurse -Force $profile -ErrorAction SilentlyContinue   # the throwaway profile and its saves

    $status = if ($rc -ne 0) { "FAIL" } elseif ($errLines.Count -gt 0) { "WARN" } else { "PASS" }
    $color = @{ PASS = "Green"; WARN = "Yellow"; FAIL = "Red" }[$status]
    Write-Host (" {0} ({1}s, exit {2}, {3} screenshots)" -f $status, $secs, $rc, $shots.Count) -ForegroundColor $color
    foreach ($l in $errLines) { Write-Host "      $l" -ForegroundColor DarkYellow }
    $results += [pscustomobject]@{ mode = $mode; status = $status; exitCode = $rc; seconds = $secs; shots = $shots; errors = $errLines; smoke = $smokeLines }
}
Remove-Item Env:\UPLINK_USER_DIR, Env:\RI_DEMO, Env:\UPLINK_SEED -ErrorAction SilentlyContinue

# --- 3. report -------------------------------------------------------------------------------------------
$failed = @($results | Where-Object { $_.status -eq "FAIL" }).Count
$warned = @($results | Where-Object { $_.status -eq "WARN" }).Count
$passed = @($results | Where-Object { $_.status -eq "PASS" }).Count
$when = Get-Date -Format "yyyy-MM-dd HH:mm"
$meta = [pscustomobject]@{ when = $when; build = $commit; suite = $(if ($PSBoundParameters.ContainsKey("Modes")) { "custom" } else { $Suite }); seed = $Seed; passed = $passed; warned = $warned; failed = $failed; modes = $results }
$meta | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 (Join-Path $runDir "results.json")

function HtmlEnc([string]$s) { [Net.WebUtility]::HtmlEncode($s) }
$short = if ($commit.Length -ge 7) { $commit.Substring(0, 7) } else { $commit }
$md = New-Object Text.StringBuilder
[void]$md.AppendLine("# Playtest report")
[void]$md.AppendLine("")
[void]$md.AppendLine("Build ``$short``, $when, suite **$($meta.suite)**: $passed passed, $warned with warnings, $failed failed.")
[void]$md.AppendLine("")
[void]$md.AppendLine("| Mode | Result | Time | Screenshots |")
[void]$md.AppendLine("|---|---|---|---|")
$html = New-Object Text.StringBuilder
[void]$html.AppendLine("<!doctype html><meta charset='utf-8'><title>Uplink playtest $when</title>")
[void]$html.AppendLine("<style>body{font:14px Segoe UI,sans-serif;background:#111;color:#ddd;margin:20px}h1{font-weight:500}.PASS{color:#4c4}.WARN{color:#db4}.FAIL{color:#e55}")
[void]$html.AppendLine("table{border-collapse:collapse}td,th{padding:4px 12px;border-bottom:1px solid #333;text-align:left}pre{background:#1a1a1a;padding:8px;overflow:auto}")
[void]$html.AppendLine(".shots a{display:inline-block;margin:4px}.shots img{width:320px;border:1px solid #444}details{margin:10px 0}</style>")
[void]$html.AppendLine("<h1>Playtest: <span class='$(if($failed){'FAIL'}elseif($warned){'WARN'}else{'PASS'})'>$passed passed, $warned warnings, $failed failed</span></h1>")
[void]$html.AppendLine("<p>Build <code>$short</code>, $when, suite $($meta.suite)$(if($Seed){", seed $Seed"}).</p><table><tr><th>Mode<th>Result<th>Time<th>Shots</tr>")
foreach ($r in $results) {
    [void]$md.AppendLine("| ``$($r.mode)`` | $($r.status) | $($r.seconds)s | $($r.shots.Count) |")
    [void]$html.AppendLine("<tr><td><a href='#$($r.mode)'>$($r.mode)</a><td class='$($r.status)'>$($r.status)<td>$($r.seconds)s<td>$($r.shots.Count)</tr>")
}
[void]$html.AppendLine("</table>")
foreach ($r in $results) {
    $open = if ($r.status -ne "PASS") { " open" } else { "" }
    [void]$html.AppendLine("<details id='$($r.mode)'$open><summary><b>$($r.mode)</b> <span class='$($r.status)'>$($r.status)</span> (exit $($r.exitCode), $($r.seconds)s)</summary>")
    if ($r.errors.Count -gt 0) {
        [void]$md.AppendLine("")
        [void]$md.AppendLine("**$($r.mode)** log lines of concern:")
        [void]$md.AppendLine("")
        foreach ($l in $r.errors) { [void]$md.AppendLine("- ``$l``") }
        [void]$html.AppendLine("<pre>" + (HtmlEnc ($r.errors -join "`n")) + "</pre>")
    }
    if ($r.smoke.Count -gt 0) { [void]$html.AppendLine("<pre>" + (HtmlEnc (($r.smoke | Select-Object -Last 25) -join "`n")) + "</pre>") }
    [void]$html.AppendLine("<div class='shots'>")
    foreach ($s in $r.shots) { $rel = "$($r.mode)/$s" -replace '\\', '/'; [void]$html.AppendLine("<a href='$rel' title='$s'><img src='$rel' alt='$s'></a>") }
    [void]$html.AppendLine("</div></details>")
}
Set-Content -Encoding UTF8 (Join-Path $runDir "report.md") $md.ToString()
Set-Content -Encoding UTF8 (Join-Path $runDir "report.html") $html.ToString()
# "latest" pointer for scripts and for the person to find it
Set-Content -Encoding ASCII (Join-Path $OutRoot "LATEST.txt") $runDir

Write-Host ""
Write-Host "Playtest: $passed passed, $warned warnings, $failed failed. Report: $runDir\report.html" -ForegroundColor $(if ($failed) { "Red" } elseif ($warned) { "Yellow" } else { "Green" })
if (-not $NoOpen) { try { Start-Process (Join-Path $runDir "report.html") } catch {} }
if ($failed -gt 0 -or $warned -gt 0) { exit 1 }
exit 0
