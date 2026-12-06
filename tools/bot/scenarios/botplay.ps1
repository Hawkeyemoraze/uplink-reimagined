# Real-play scenario for a running game under bot control (docs/reimagined/BOT.md, "Real play" and "Ledger").
#   tools\bot\scenarios\botplay.ps1 -Dir C:\temp\bot [-Steps 120]
# Plays one contract through the real screens and tools (`play`), then checks the ledger. It does not require the attempt
# to be paid: the trace is live and may win. It fails if the bot never gets going, if the ledger and the balance disagree,
# or if the attempt never ends.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [int] $Steps = 120
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|[| ])$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

$null = Bot "ledger reset"
$bal0 = Field (Bot "state") "balance"
$outcome = ""
for ($i = 0; $i -lt $Steps; $i++) {
    $r = Bot "play auto"
    if ($r -match "outcome=(\w+)") { $outcome = $Matches[1]; Write-Host $r.Trim(); break }
    Start-Sleep -Milliseconds 800
}
Check ($outcome -ne "") "the attempt ended with an outcome within $Steps steps ($outcome)"
$s = Bot "play stats"; Write-Host $s
Check ((Field $s "attempts") -ge 1) "one attempt is recorded"
$l = Bot "ledger"; Write-Host $l
$bal1 = Field (Bot "state") "balance"
Check ((Field $l "end") -eq $bal1) "the ledger's end ($(Field $l 'end')) is the balance ($bal1)"
Check (((Field $l "start") + (Field $l "earned") - (Field $l "spent")) -eq (Field $l "end")) "start + earned - spent = end"
Check ($l -match "spent\|Uplink Corporation Software sales") "tool purchases are in the ledger"
if ($outcome -eq "paid") { Check ($l -match "(?m)^job\|.*\|play$") "the paid job is listed with employer and company" }
if ($failed) { exit 1 }
Write-Host "botplay scenario passed"
