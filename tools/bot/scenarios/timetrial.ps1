# Time-trial scenario for a running game under bot control (docs/reimagined/TIMETRIAL.md).
#   tools\bot\scenarios\timetrial.ps1 -Dir C:\temp\bot [-Steps 240]
# `timetrial setup who=bot` buys the starting tools, takes the day-one job, builds the bounce route and connects; the bot then
# plays it with `play step` while the recorder watches. Checks the setup (job, file, size), the recorded timestamps and the
# result file. It does not require the file to be copied: the live trace may win, or a Security v2 puzzle may block the bot.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [int] $Steps = 240
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|[| ])$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

# a bot attempt from an earlier scenario must be over
for ($i = 0; $i -lt 90; $i++) { $o = Bot "play step"; if ($o -match "idle|outcome=") { break }; Start-Sleep 1 }
$r = Bot "timetrial setup who=bot hops=5"
Check ($r -match "^ok") "setup accepted ($($r.Trim()))"
$status = ""
for ($i = 0; $i -lt $Steps; $i++) {
    $status = Bot "timetrial status"
    if ($status -match "state=done") { break }
    if ($status -match "state=armed") { $null = Bot "play step" }
    Start-Sleep -Milliseconds 700
}
Write-Host $status.Trim()
Check ($status -match "state=done") "the run ended within $Steps steps"
$res = Bot "timetrial result"; Write-Host $res
Check ($res -match "outcome=(copied|traced|disconnected)") "the run has an outcome"
Check ($res -match "target=\S+" -and (Field $res "size_gq") -ge 1) "the result names the target, file and size"
$t = Field $res "trace_start_s"; $c = Field $res "crack_start_s"
Check ((-not [double]::IsNaN($c)) -or ($res -match "crack_start_s=-")) "crack start is recorded or absent"
if (-not [double]::IsNaN($c)) { Check (-not [double]::IsNaN($t)) "a trace start is recorded once cracking started" }
if ($res -match "outcome=copied") {
    Check ((Field $res "copy_end_s") -ge (Field $res "copy_start_s")) "copy ended after it started"
    Check ((Field $res "copy_start_s") -ge (Field $res "login_s")) "copying started after the login (login $(Field $res 'login_s'), copy start $(Field $res 'copy_start_s'), crack end $(Field $res 'crack_end_s'))"
}
if ($failed) { exit 1 }
Write-Host "timetrial scenario passed"
