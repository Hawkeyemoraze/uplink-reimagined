# ReImagined: run the bot scenarios, then a timed bot session, against a real uplink.exe with a throwaway profile.
#   tools\bot\session.ps1 -PlayDir <play folder> -OutDir <results folder> [-Minutes 10]
# Writes <OutDir>\bot-results.json: steps (name, status PASS/FAIL/SKIP, detail) and stats (balance, peakHeat, hacked).
# The bot command "newagent [handle] [background=<id>] [city=<Name_With_Underscores>]" creates and logs in a fresh agent;
# set RI_BOT_AGENT_ARGS="background=thief city=Tokyo" to choose. SKIP is reported only if that fails.
param(
    [Parameter(Mandatory = $true)] [string] $PlayDir,
    [Parameter(Mandatory = $true)] [string] $OutDir,
    [int] $Minutes = 10
)
$ErrorActionPreference = "Continue"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$botDir = Join-Path $OutDir "bot"; $profile = Join-Path $OutDir "profile"
New-Item -ItemType Directory -Force -Path $botDir, $profile | Out-Null
$bot = Join-Path $PSScriptRoot "bot.ps1"
$steps = New-Object System.Collections.ArrayList
$stats = [ordered]@{ startBalance = $null; spent = 0; earned = 0; balance = $null; peakHeat = $null; hacked = $null }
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
    $loggedIn = ($st -match "handle=\S")
    if (-not $loggedIn) {
        # no saved agent needed: the bot creates one (new world + registration, ~30 s)
        $na = ""
        try { $na = (& $bot -Dir $botDir -Raw -TimeoutSec 180 "newagent BotAgent $env:RI_BOT_AGENT_ARGS") -join "`n" } catch { }
        if ($na -match "^ok") { Step "new agent" "PASS" $na } else { Step "new agent" "FAIL" $na }
        $st = (& $bot -Dir $botDir -Raw "state") -join "`n"; $loggedIn = ($st -match "handle=\S")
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
    # timed session: run at speed 3 and sample state/heat/missions every 15 s
    & $bot -Dir $botDir -Raw "click hud_speed 3" | Out-Null
    $end = (Get-Date).AddMinutes($Minutes); $peak = 0; $bal0 = Field $st "balance"; $stats.startBalance = $bal0; $prevBal = $bal0; $samples = 0; $errs = 0
    while ((Get-Date) -lt $end) {
        Start-Sleep 15
        try {
            $s = (& $bot -Dir $botDir -Raw "state") -join "`n"; $h = (& $bot -Dir $botDir -Raw "heat") -join "`n"
            $b = Field $s "balance"
            if ($b -ne $null) {   # a drop between two samples counts as spending (tools, hardware, fees), a rise as earnings
                if ($prevBal -ne $null) { if ($b -lt $prevBal) { $stats.spent += ($prevBal - $b) } else { $stats.earned += ($b - $prevBal) } }
                $prevBal = $b; $stats.balance = $b
            }
            foreach ($m in [regex]::Matches($h, '\|(\d+(?:\.\d+)?)')) { $v = [double]$m.Groups[1].Value; if ($v -gt $peak) { $peak = $v } }
            $samples++
        } catch { $errs++ }
        if ($p.HasExited) { Step "timed session" "FAIL" "game exited after $samples samples (crash?)"; return }
    }
    $stats.peakHeat = $peak
    & $bot -Dir $botDir -Raw "shot" | Out-Null
    Step "timed session" $(if ($errs -gt 0) { "WARN" } else { "PASS" }) "$Minutes min, $samples samples, credits: start $bal0, spent $($stats.spent), earned $($stats.earned), end $($stats.balance); peak heat $peak, $errs bot errors"
}
finally {
    if (-not $p.HasExited) { try { $p.Kill() } catch { } }
    Remove-Item Env:\UPLINK_BOT_DIR, Env:\UPLINK_USER_DIR -ErrorAction SilentlyContinue
    Save
}
