# Paid-job scenario for a running game under bot control (docs/reimagined/BOT.md, "Paid jobs").
#   tools\bot\scenarios\jobs.ps1 -Dir C:\temp\bot [-Count 3]
# Plays contracts end to end with the bot `job` command and exits 1 unless money, hacked companies and the job count go up.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [int] $Count = 3
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|[| ])$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

$bal0 = Field (Bot "state") "balance"
$r = Bot "job auto $Count"
Write-Host $r
$s = Bot "job stats"
Write-Host $s
Check ((Field $s "done") -ge 1) "at least one paid job finished"
Check ((Field $s "earned") -gt 0) "the jobs paid money (earned=$(Field $s 'earned'))"
Check ((Field (Bot "state") "balance") -gt $bal0) "the balance went up ($bal0 -> $(Field (Bot 'state') 'balance'))"
Check ((Field $s "companies") -ge 1) "a company was hacked"
if ($failed) { exit 1 }
Write-Host "jobs scenario passed"
