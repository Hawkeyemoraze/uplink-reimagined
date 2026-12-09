# ReImagined: F0-4 smoke tests for Windows (CI and local use).
#
#   pwsh tools/ci/smoke-windows.ps1 [-BinDir build\windows-x64\bin\RelWithDebInfo] [-OutDir build\smoke] [-Modes menu,saveload] [-Renderer d3d11|gl]
#
# -Renderer picks the renderer (UPLINK_RENDERER): d3d11 is the game's default on Windows (native Direct3D 11;
# GitHub's runners use WARP, Microsoft's software D3D11), gl the OpenGL fallback. With d3d11 a mode also fails
# if the game fell back to OpenGL.
#
# Runs the real uplink.exe windowed with --smoketest=<mode>. Needs a desktop
# session with OpenGL (GitHub's windows runners have one, but only Microsoft's
# GDI OpenGL 1.1, which is enough for Uplink's fixed-function renderer).
param(
    [string]   $BinDir = "build\windows-x64\bin\RelWithDebInfo",
    [string]   $OutDir = "build\smoke",
    [string[]] $Modes  = @("menu", "saveload", "features", "ui", "missions", "missionsweep", "story", "opening", "economy", "ransom", "coverup", "botplay", "timetrial", "rivalsui", "startscreen", "gatewaylinks", "disconnect", "savefixtures", "uitour", "uiinteract"),   # features covers the A5 notepad, ui the window/pointer handlers
    [int]      $TimeoutSec = 180,
    [string]   $Renderer = "",
    # ReImagined: "WxH" runs the game with that logical screen size at UI scale 100% (e.g. 1920x1080), so the UI modes
    # check a layout beyond the default window; the window may be larger than the runner's desktop
    [string]   $Screen = ""
)
$ErrorActionPreference = "Stop"
# No modal error boxes (a failed assert must exit non-zero, not wait for a click) and a fixed world, so a mode never
# fails because the random world lacked something. RI_SMOKE_RANDOM=1 or an explicit UPLINK_SEED overrides.
$env:UPLINK_NO_DIALOGS = "1"
if (-not $env:UPLINK_SEED -and $env:RI_SMOKE_RANDOM -ne "1") { $env:UPLINK_SEED = "1" }
if ($Renderer) { $env:UPLINK_RENDERER = $Renderer }
# UI QA (uitour, uiinteract): known findings are tracked in tests/reimagined/uiqa/known.txt. The Windows layout is not
# listed there yet, so on Windows the two modes only report (RI_UIQA_ADVISORY) until a first run has been reviewed.
if (-not $env:RI_UIQA_KNOWN) { $env:RI_UIQA_KNOWN = (Resolve-Path (Join-Path $PSScriptRoot "..\..\tests\reimagined\uiqa\known.txt")).Path }
if (-not $env:RI_UIQA_ADVISORY) { $env:RI_UIQA_ADVISORY = "1" }
$BinDir = (Resolve-Path $BinDir).Path
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$exe = Join-Path $BinDir "uplink.exe"
# Batch 6: golden save fixtures live in the repo (the savefixtures mode reads them)
if (-not $env:RI_SAVE_FIXTURES) { $env:RI_SAVE_FIXTURES = (Resolve-Path (Join-Path $PSScriptRoot "..\..\tests\reimagined\fixtures\saveblocks")).Path }

# Where the game keeps debug.log/saves: next to the exe today; %APPDATA% after F0-2.
$userDirs = @((Join-Path $BinDir "users"), (Join-Path $env:APPDATA "UplinkReImagined"))
# Every mode gets its own empty profile folder (UPLINK_USER_DIR) inside its output folder, so no mode
# sees files an earlier one left (window layouts, options) and a local run never touches your own
# profile. A caller that sets UPLINK_USER_DIR keeps that folder for every mode.
$ownUserDir = [bool]$env:UPLINK_USER_DIR

function Add-Summary([string]$line) { if ($env:GITHUB_STEP_SUMMARY) { Add-Content $env:GITHUB_STEP_SUMMARY $line } }
Add-Summary "### Smoke tests (Windows$(if ($Renderer) { ", $Renderer" }))"

$failed = $false
foreach ($mode in $Modes) {
    $out = Join-Path $OutDir $mode
    if (Test-Path $out) { Remove-Item -Recurse -Force $out }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $modeUserDirs = $userDirs
    if (-not $ownUserDir) {
        $env:UPLINK_USER_DIR = Join-Path $out "profile"
        New-Item -ItemType Directory -Force -Path $env:UPLINK_USER_DIR | Out-Null
        $modeUserDirs = @($env:UPLINK_USER_DIR) + $userDirs
    }
    # Fresh profile for every run (CI runners are clean; locally this clears test leftovers only).
    foreach ($d in $userDirs) {
        foreach ($f in @("debug.log", "SmokeTestAgent.usr", "SmokeTestAgent.tmp")) {
            $p = Join-Path $d $f; if (Test-Path $p) { Remove-Item -Force $p }
        }
    }

    Write-Host "::group::smoke test: $mode"
    $gameArgs = @("-graphics_fullscreen", "--smoketest=$mode", "--smoketest-out=$out", "--smoketest-timeout=$TimeoutSec")
    if ($Screen -match '^(\d+)x(\d+)$') { $gameArgs += @("!graphics_screenwidth", $Matches[1], "!graphics_screenheight", $Matches[2], "!graphics_uiscale", "100") }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $p = Start-Process -FilePath $exe -ArgumentList $gameArgs -WorkingDirectory $BinDir -PassThru
    $null = $p.Handle   # keep a handle so ExitCode is available after the wait
    if (-not $p.WaitForExit(($TimeoutSec + 30) * 1000)) { $p.Kill(); $rc = 124 } else { $rc = $p.ExitCode }
    $secs = [int]$sw.Elapsed.TotalSeconds

    $log = $modeUserDirs | ForEach-Object { Join-Path $_ "debug.log" } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($log) {
        Copy-Item $log (Join-Path $out "debug.log")
        Select-String -Path $log -Pattern '\[smoketest\]|Graphics:' | ForEach-Object { $_.Line }
        if ($Renderer -eq "d3d11" -and $rc -eq 0 -and -not (Select-String -Path $log -Pattern 'Direct3D 11 renderer on' -Quiet)) {
            Write-Host "::error title=Smoke test $mode::the game did not start the Direct3D 11 renderer"
            $rc = 3
        }
        if ($rc -ne 0) { Write-Host "--- last lines of debug.log ---"; Get-Content $log -Tail 60 }
    } else { Write-Host "(no debug.log found in $($userDirs -join ', '))" }
    Write-Host "::endgroup::"

    if ($rc -eq 0) { Write-Host "PASS  $mode (${secs}s)"; Add-Summary "- ✅ ``$mode`` passed in ${secs}s" }
    else {
        Write-Host "::error title=Smoke test $mode failed::exit code $rc after ${secs}s (2 = watchdog timeout, 124 = hung)"
        Add-Summary "- ❌ ``$mode`` failed (exit code $rc) after ${secs}s"
        $failed = $true
    }
}
if (-not $ownUserDir) { Remove-Item Env:UPLINK_USER_DIR -ErrorAction SilentlyContinue }
if ($failed) { exit 1 }
