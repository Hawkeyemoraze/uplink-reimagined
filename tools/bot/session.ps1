# ReImagined: run the bot scenarios, then a timed bot session, against a real uplink.exe with a throwaway profile.
#   tools\bot\session.ps1 -PlayDir <play folder> -OutDir <results folder> [-Minutes 10]
# Writes <OutDir>\bot-results.json: steps (name, status PASS/FAIL/SKIP, detail) and stats (balance, peakHeat, hacked).
# The bot command "newagent [handle] [background=<id>] [city=<Name_With_Underscores>]" creates and logs in a fresh agent;
# set RI_BOT_AGENT_ARGS="background=thief city=Tokyo" to choose. SKIP is reported only if that fails.
param(
    [Parameter(Mandatory = $true)] [string] $PlayDir,
    [Parameter(Mandatory = $true)] [string] $OutDir,
    [int] $Minutes = 10,
    [int] $ShortcutMinutes = 1      # extra minutes of the shortcut ("job auto": no cracking, no trace), reported separately; 0 = none
)
$ErrorActionPreference = "Continue"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$botDir = Join-Path $OutDir "bot"; $profile = Join-Path $OutDir "profile"
New-Item -ItemType Directory -Force -Path $botDir, $profile | Out-Null
$bot = Join-Path $PSScriptRoot "bot.ps1"
$steps = New-Object System.Collections.ArrayList
$stats = [ordered]@{ startBalance = $null; spent = 0; earned = 0; balance = $null; peakHeat = $null; hacked = $null; realPlay = $null; shortcut = $null; ledger = $null }
function Step($n, $s, $d) { [void]$steps.Add([pscustomobject]@{ name = $n; status = $s; detail = $d }) }
function Save { [pscustomobject]@{ steps = $steps; stats = $stats } | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 (Join-Path $OutDir "bot-results.json") }

$exe = Join-Path $PlayDir "uplink.exe"
if (-not (Test-Path $exe)) { Step "start game" "FAIL" "no uplink.exe in $PlayDir"; Save; exit 1 }
$env:UPLINK_NO_DIALOGS = "1"; $env:UPLINK_BOT_DIR = $botDir; $env:UPLINK_USER_DIR = $profile
$p = Start-Process -FilePath $exe -ArgumentList "-graphics_fullscreen" -WorkingDirectory $PlayDir -PassThru
try {
    $st = ""
    try { $st = (& $bot -Dir $botDir -Raw -TimeoutSec 90 "state") -join "`n" } catch { }
    if (-not $st) { Step "start game" "FAIL" "no bot reply in 90 s"; return }
    Step "start game" "PASS" "bot answers"
    function Field($t, $n) { if ($t -match "(?m)(?:^|\|)$n=(-?[\d.]+)") { [double]$Matches[1] } else { $null } }
    $loggedIn = ($st -match "handle=(?!NEWAGENT)\S")      # NEWAGENT is the first-run intro game, not an agent
    if (-not $loggedIn) {
        # no saved agent needed: the bot creates one (new world + registration, ~30 s)
        $na = ""
        # the game is still starting for a few seconds (login menu or first-run intro not up yet): newagent says so, so ask again
        for ($try = 0; $try -lt 45; $try++) {
            try { $na = (& $bot -Dir $botDir -Raw -TimeoutSec 180 "newagent BotAgent $env:RI_BOT_AGENT_ARGS") -join "`n" } catch { }
            if ($na -notmatch "still starting") { break }
            Start-Sleep -Seconds 2
        }
        if ($na -match "^ok") { Step "new agent" "PASS" $na } else { Step "new agent" "FAIL" $na }
        $st = (& $bot -Dir $botDir -Raw "state") -join "`n"; $loggedIn = ($st -match "handle=(?!NEWAGENT)\S")
    }
    if (-not $loggedIn) {
        foreach ($s in "economy", "missions", "rivals") { Step "scenario $s" "SKIP" "no logged-in agent" }
        Step "timed session" "SKIP" "no logged-in agent"
        return
    }
    foreach ($f in Get-ChildItem (Join-Path $PSScriptRoot "scenarios") -Filter *.ps1) {
        $o = & powershell -NoProfile -ExecutionPolicy Bypass -File $f.FullName -Dir $botDir 2>&1
        $o | Set-Content (Join-Path $OutDir ("scenario-" + $f.BaseName + ".log"))
        Step ("scenario " + $f.BaseName) $(if ($LASTEXITCODE -eq 0) { "PASS" } else { "FAIL" }) (($o | Where-Object { $_ -match "^FAIL" } | Select-Object -First 2) -join "; ")
    }
    # timed session. Real play (default): the bot plays contracts through the real screens and tools at normal speed with the
    # trace live, one decision per second ("play auto"). Then -ShortcutMinutes of the shortcut (no cracking, no trace, "job auto").
    # Exact money, hacks and heat come from the bot "ledger" command, not from samples.
    & $bot -Dir $botDir -Raw "ledger reset" | Out-Null
    $end = (Get-Date).AddMinutes($Minutes); $bal0 = Field $st "balance"; $nSteps = 0; $errs = 0; $lastShot = Get-Date
    while ((Get-Date) -lt $end) {
        try { $o = (& $bot -Dir $botDir -Raw -TimeoutSec 30 "play auto") -join "`n"; if ($o -match "error") { $errs++ }; $nSteps++ } catch { $errs++ }
        if ($p.HasExited) { Step "real play" "FAIL" "game exited after $nSteps steps (crash?)"; return }
        Start-Sleep -Milliseconds 700
    }
    $ps = (& $bot -Dir $botDir -Raw "play stats") -join "`n"; $pl = (& $bot -Dir $botDir -Raw "play log") -join "`n"
    Set-Content (Join-Path $OutDir "bot-play.log") $pl
    function Num($t, $n) { if ($t -match "(?m)(?:^|[| ])$n=(-?[\d.]+)") { [double]$Matches[1] } else { 0 } }
    $stats.realPlay = [ordered]@{ attempts = Num $ps "attempts"; paid = Num $ps "paid"; traced = Num $ps "traced"; bailed = Num $ps "bailed"; failed = Num $ps "failed"; earned = Num $ps "earned" }
    Step "real play" $(if ((Num $ps "attempts") -lt 1) { "WARN" } else { "PASS" }) "shortcut-free: $($stats.realPlay.attempts) attempts, $($stats.realPlay.paid) paid ($($stats.realPlay.earned) credits), $($stats.realPlay.traced) traced, $($stats.realPlay.bailed) bailed, $($stats.realPlay.failed) failed, $errs bot errors"

    $jobEnd = (Get-Date).AddMinutes($ShortcutMinutes)
    # a real-play attempt still on the wire must finish first
    for ($i = 0; $i -lt 90; $i++) { $o = (& $bot -Dir $botDir -Raw "play step") -join "`n"; if ($o -match "idle|outcome=") { break }; Start-Sleep 1 }
    while ($ShortcutMinutes -gt 0 -and (Get-Date) -lt $jobEnd) {
        try { Add-Content (Join-Path $OutDir "bot-jobs.log") ((& $bot -Dir $botDir -Raw -TimeoutSec 30 "job auto 2") -join "`n") } catch { $errs++ }
        Start-Sleep 5
    }
    $js = (& $bot -Dir $botDir -Raw "job stats") -join "`n"
    $stats.shortcut = [ordered]@{ jobs = Num $js "done"; failed = Num $js "failed"; earned = Num $js "earned" }
    if ($ShortcutMinutes -gt 0) { Step "shortcut jobs" "PASS" "SHORTCUT, no cracking and no trace: $($stats.shortcut.jobs) jobs, $($stats.shortcut.earned) credits" }

    $lg = (& $bot -Dir $botDir -Raw "ledger") -join "`n"
    Set-Content (Join-Path $OutDir "bot-ledger.txt") $lg
    $peak = 0; $hackedSet = @{}
    foreach ($l in ($lg -split "`n")) {
        if ($l -match "^heat\|corp:.*\|([\d.]+)$" -or $l -match "^heat\|feds\|([\d.]+)$") { $v = [double]$Matches[1]; if ($v -gt $peak) { $peak = $v } }
        if ($l -match "^hacked\|(.+)\|\d+$") { $hackedSet[$Matches[1]] = 1 }
    }
    $stats.balance = Num $lg "end"; $stats.peakHeat = $peak; $stats.hacked = $hackedSet.Count
    $stats.ledger = [ordered]@{ start = Num $lg "start"; spent = Num $lg "spent"; earned = Num $lg "earned"; end = Num $lg "end" }
    $stats.startBalance = $stats.ledger.start; $stats.spent = $stats.ledger.spent; $stats.earned = $stats.ledger.earned   # exact, from the bot ledger
    & $bot -Dir $botDir -Raw "shot" | Out-Null
    Step "timed session" $(if ($errs -gt 0) { "WARN" } else { "PASS" }) "$Minutes min real play + $ShortcutMinutes min shortcut; credits $($stats.ledger.start) start, $($stats.ledger.spent) spent, $($stats.ledger.earned) earned, $($stats.ledger.end) end; companies hacked $($stats.hacked); peak heat $peak; $errs bot errors"
}
finally {
    # ReImagined: a game that died on its own leaves its exit code and logs beside the results (a crash otherwise says only "no reply")
    if ($p.HasExited) {
        try { "exit code $($p.ExitCode)" | Set-Content (Join-Path $OutDir "game-exit.txt") } catch { }
        foreach ($d in $profile, $PlayDir) { Get-ChildItem $d -Recurse -Include debug.log, console.log, *.dmp, crash*.txt -ErrorAction SilentlyContinue | Select-Object -First 6 | ForEach-Object { try { Copy-Item $_.FullName (Join-Path $OutDir ("game-" + $_.Name)) -Force } catch { } } }
    }
    if (-not $p.HasExited) { try { $p.Kill() } catch { } }
    Remove-Item Env:\UPLINK_BOT_DIR, Env:\UPLINK_USER_DIR -ErrorAction SilentlyContinue
    Save
}
