# ReImagined: time trial, a human and the real-play bot on the same day-one job (docs/reimagined/TIMETRIAL.md).
#
#   tools\timetrial.ps1 -Who human [-Seed 3] [-Relays 5]    you play: straight to the target's login, trace live, clock running
#   tools\timetrial.ps1 -Who bot   [-Seed 3] [-Relays 5]    the real-play bot plays the identical setup
#   tools\timetrial.ps1 -Who compare                         side by side table of the latest human and bot results
#
# The game starts with --timetrial=<relays> --seed=<n>: a fresh agent with the starting tools, the job the bot takes (best-paying
# playable contract), the bot's bounce route, connected, at the login screen. The trace starts the moment a cracking tool starts,
# as it does for the bot. A pinned note on screen shows the file, its size and the target. Timestamps (trace start, crack start/end,
# login, copy start/end, trace caught or disconnect) are recorded and a result file is written; this script copies it to
# <PlayDir>\timetrial-results\ and prints it. All times are from the start of cracking: the moment Password_Breaker is aimed at the login box, which also starts the trace. A throwaway profile (UPLINK_USER_DIR) is used, so your saves are untouched.
param(
    [ValidateSet("human", "bot", "compare")] [string] $Who = "human",
    [string] $PlayDir = "C:\Documents\Uplink Project\play",
    [int] $Seed = 3,
    [int] $Relays = 5,
    [int] $TimeoutMinutes = 10
)
$ErrorActionPreference = "Stop"
$results = Join-Path $PlayDir "timetrial-results"
New-Item -ItemType Directory -Force -Path $results | Out-Null

function Read-Result($file) {
    $h = [ordered]@{}
    foreach ($l in (Get-Content $file)) {
        if ($l -match '^(\w+)=(.*)$') { $h[$Matches[1]] = $Matches[2] }
    }
    $h
}
function Show-Compare {
    $hf = Get-ChildItem $results -Filter "human-seed$Seed-*.txt" -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch "playlog" } | Sort-Object LastWriteTime | Select-Object -Last 1
    $bf = Get-ChildItem $results -Filter "bot-seed$Seed-*.txt" -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch "playlog" } | Sort-Object LastWriteTime | Select-Object -Last 1
    if (-not $hf -or -not $bf) { Write-Host "Need both a human and a bot result for seed $Seed in $results" -ForegroundColor Yellow; return }
    $h = Read-Result $hf.FullName; $b = Read-Result $bf.FullName
    $lines = @("seed $Seed, relays $($h.relays), job: copy $($h.file) ($($h.size_gq) GQ) from $($h.target) ($($h.company))")
    if ($h.target -ne $b.target -or $h.file -ne $b.file) { $lines += "WARNING: the two runs did not get the same job (bot: $($b.file) on $($b.target))" }
    $lines += ("{0,-18} {1,-22} {2,-22}" -f "", "human", "bot")
    $lines += ("{0,-18} {1,-22} {2,-22}" -f "outcome", $h.outcome, $b.outcome)
    foreach ($k in "find_tools_s", "aim_delay_s", "trace_start_s", "crack_start_s", "crack_end_s", "puzzle_start_s", "puzzle_end_s", "login_s", "copy_start_s", "copy_end_s", "end_s") {
        $f = { param($r) if ($r[$k]) { ($r[$k] -split " ")[0] + $(if ($r[$k] -match "trace_left=(-?\d+)") { "  (trace left " + $Matches[1] + ")" } else { "" }) } else { "-" } }
        $lines += ("{0,-18} {1,-22} {2,-22}" -f $k, (& $f $h), (& $f $b))
    }
    foreach ($k in "crack_s", "copy_s", "total_to_copy_s") { $lines += ("{0,-18} {1,-22} {2,-22}" -f $k, $h[$k], $b[$k]) }
    $lines | ForEach-Object { Write-Host $_ }
    $out = Join-Path $results "compare-seed$Seed.txt"; $lines | Set-Content $out
    Write-Host "Saved $out"
}

if ($Who -eq "compare") { Show-Compare; exit 0 }

$exe = Join-Path $PlayDir "uplink.exe"
if (-not (Test-Path $exe)) { Write-Host "No uplink.exe in $PlayDir. Run the updater first." -ForegroundColor Red; exit 1 }
$running = Get-Process -Name "uplink" -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($PlayDir, [System.StringComparison]::OrdinalIgnoreCase) }
if ($running) { Write-Host "Close Uplink first, then run the time trial again." -ForegroundColor Yellow; exit 1 }

$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$work = Join-Path $results "run-$Who-$stamp"
$profile = Join-Path $work "profile"; $botDir = Join-Path $work "bot"
New-Item -ItemType Directory -Force -Path $profile, $botDir | Out-Null
$env:UPLINK_USER_DIR = $profile; $env:UPLINK_NO_DIALOGS = "1"
if ($Who -eq "bot") { $env:UPLINK_BOT_DIR = $botDir } else { Remove-Item Env:\UPLINK_BOT_DIR -ErrorAction SilentlyContinue }
$gameArgs = "-graphics_fullscreen --timetrial=$Relays --seed=$Seed --who=$Who"
Write-Host "Starting the time trial ($Who, seed $Seed, $Relays relays). The game makes a new agent first (about 30 s)." -ForegroundColor Cyan
if ($Who -eq "human") { Write-Host "When the login screen shows: Utilities > Password_Breaker, click the Code box, Proceed, File Server, File_Copier on the file named in the note at the top. The clock runs from the moment the login screen is up." -ForegroundColor Cyan }
$p = Start-Process -FilePath $exe -ArgumentList $gameArgs -WorkingDirectory $PlayDir -PassThru
$resultFile = Join-Path $profile "timetrial-$Who.txt"
try {
    if ($Who -eq "bot") {
        $bot = Join-Path $PSScriptRoot "bot\bot.ps1"
        $end = (Get-Date).AddMinutes($TimeoutMinutes); $armed = $false
        while ((Get-Date) -lt $end -and -not $p.HasExited) {
            $st = ""
            try { $st = (& $bot -Dir $botDir -Raw -TimeoutSec 30 "timetrial status") -join "`n" } catch { Start-Sleep 1; continue }
            if ($st -match "state=done") { break }
            if ($st -match "state=armed") { try { & $bot -Dir $botDir -Raw -TimeoutSec 30 "play step" | Out-Null } catch { } }
            Start-Sleep -Milliseconds 700
        }
        try { & $bot -Dir $botDir -Raw "play log" | Set-Content (Join-Path $results "playlog-bot-seed$Seed-$stamp.txt") } catch { }
        Start-Sleep 2
    } else {
        # the human run ends when the result is written (file copied, trace landed or disconnected); give a moment to read the screen, then close the game
        $end = (Get-Date).AddMinutes($TimeoutMinutes)
        while ((Get-Date) -lt $end -and -not $p.HasExited -and -not (Test-Path $resultFile)) { Start-Sleep -Milliseconds 500 }
        if (Test-Path $resultFile) { Write-Host "Result is in. The game stays open so you can look; close it when done." -ForegroundColor Green; $p.WaitForExit(120000) | Out-Null }
    }
} finally {
    if (-not $p.HasExited -and $Who -eq "bot") { try { $p.Kill() } catch { } }
    Remove-Item Env:\UPLINK_BOT_DIR, Env:\UPLINK_USER_DIR -ErrorAction SilentlyContinue
}
if (-not (Test-Path $resultFile)) { Write-Host "No result file was written (the game closed or timed out before the run ended)." -ForegroundColor Red; exit 1 }
$dest = Join-Path $results "$Who-seed$Seed-$stamp.txt"
Copy-Item $resultFile $dest
Get-Content $dest | ForEach-Object { Write-Host $_ }
Write-Host "Saved $dest"
exit 0
