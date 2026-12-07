# ReImagined (render overhaul): frame time of each renderer on Windows (CI and local use).
#
#   pwsh tools/ci/frametime-windows.ps1 [-BinDir build\windows-x64\bin\RelWithDebInfo] [-OutDir build\frametime] [-Renderers gl,d3d11,present] [-NoVsync]
#
# Runs the perf measuring mode (docs/reimagined/PERFORMANCE.md) once per renderer (UPLINK_RENDERER) with one
# simulated day, and prints its frame lines: display() time (the game drawing every button) and the
# GciSwapBuffers part of it ("present": submitting batches, scaling, the swap). On GitHub's runners both are in
# software (GDI OpenGL 1.1, WARP); on a real PC this is the GPU comparison. The presenter (GL drawing copied into
# D3D11, the path before the native renderer) needs a GL driver with framebuffer objects, so it falls back to plain
# OpenGL on the runners.
# -NoVsync (UPLINK_NOVSYNC=1) turns vertical sync off and, for Direct3D 11, waits for the GPU to finish each frame, so the
# numbers are what drawing costs instead of the display's refresh interval (a vsynced run reads about 16.7 ms at 60 Hz).
[CmdletBinding(PositionalBinding = $false)]
param(
    [string]   $BinDir = "build\windows-x64\bin\RelWithDebInfo",
    [string]   $OutDir = "build\frametime",
    [string[]] $Renderers = @("gl", "present", "d3d11"),
    [int]      $TimeoutSec = 300,
    [switch]   $NoVsync
)
$ErrorActionPreference = "Stop"
$env:UPLINK_NO_DIALOGS = "1"
if ($NoVsync) { $env:UPLINK_NOVSYNC = "1" }
if (-not $env:UPLINK_SEED) { $env:UPLINK_SEED = "101" }
if (-not $env:RI_PERF_DAYS) { $env:RI_PERF_DAYS = "1" }
$BinDir = (Resolve-Path $BinDir).Path
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$exe = Join-Path $BinDir "uplink.exe"
$userDirs = @((Join-Path $BinDir "users"), (Join-Path $env:APPDATA "UplinkReImagined"))
$rows = @()
foreach ($r in $Renderers) {
    $out = Join-Path $OutDir $r
    if (Test-Path $out) { Remove-Item -Recurse -Force $out }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    foreach ($d in $userDirs) { if (Test-Path $d) { Get-ChildItem $d -Filter "*.usr" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue } }
    $env:UPLINK_RENDERER = $r
    $env:RI_PERF_OUT = $out
    $p = Start-Process -FilePath $exe -ArgumentList @("-graphics_fullscreen", "--smoketest=perf", "--smoketest-out=$out", "--smoketest-timeout=$TimeoutSec") -WorkingDirectory $BinDir -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(($TimeoutSec + 30) * 1000)) { $p.Kill() }
    $log = Join-Path $out "perf.log"
    $found = $false
    if (Test-Path $log) {
        Select-String -Path $log -Pattern 'frames \(' | ForEach-Object { Write-Host "${r}: $($_.Line)"; $rows += "| $r | $($_.Line) |"; $found = $true }
    }
    if (-not $found) { Write-Host "${r}: no frame result (exit code $($p.ExitCode))"; $rows += "| $r | no result (exit $($p.ExitCode)) |" }
    $dbg = $userDirs | ForEach-Object { Join-Path $_ "debug.log" } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($dbg) { Copy-Item $dbg (Join-Path $out "debug.log"); Select-String -Path $dbg -Pattern 'Graphics:' | ForEach-Object { Write-Host "  $($_.Line)" } }
}
Remove-Item Env:UPLINK_RENDERER -ErrorAction SilentlyContinue
Remove-Item Env:UPLINK_NOVSYNC -ErrorAction SilentlyContinue
if ($env:GITHUB_STEP_SUMMARY) {
    Add-Content $env:GITHUB_STEP_SUMMARY "### Frame time (Windows runner, software rendering)"
    Add-Content $env:GITHUB_STEP_SUMMARY "| renderer | result |"
    Add-Content $env:GITHUB_STEP_SUMMARY "|---|---|"
    $rows | ForEach-Object { Add-Content $env:GITHUB_STEP_SUMMARY $_ }
}
