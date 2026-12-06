# Mission-template scenario for a running game under bot control (docs/reimagined/MISSIONS.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\missions.ps1 -Dir C:\temp\bot [-Company "Amazin Marketplace"] [-Rolls 80]
# Drives mission generation only through bot commands (mission, econ) and exits 1 on the first failed check.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [string] $Company = "",
    [int] $Rolls = 80
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|[| ])$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
function Effective([string]$view, [string]$id) { if ($view -match "(?m)^(?:mission|chain)\|$id\|[^\r\n]*effective=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

$t = Bot "mission templates"
Check ($t -match "mission\|stealfile\|" -and $t -match "chain\|takedown\|") "templates and chains are loaded"
Check ((Bot "mission twists") -match "twist\|timed\|") "twists are loaded"
Check ((Bot "mission tracked") -match "b6=1") "this profile has the B6 mission content (use a new agent if not)"

if ($Company -eq "") { $Company = ((Bot "econ list 1") -split "\|")[0].Trim() }
Write-Host "company: $Company"
$v = Bot "mission view $Company"
Check ($v -match "stress=" -and $v -match "life=") "employer state is readable ($(($v -split "`n")[0]))"
Check ($v -match "(?m)^mission\|destroyfile\|eligible=") "templates are weighed for the employer"

# A cash crunch changes what the company posts: it drains the treasury, then the view and the picker follow.
$before = Effective $v "removecomputer"
$null = Bot "econ pay $Company 2000000000 ransom"
$null = Bot "econ pay $Company 2000000000 ransom"
$v2 = Bot "mission view $Company"
Write-Host (($v2 -split "`n")[0])
Check ((Effective $v2 "removecomputer") -le $before) "a drained treasury does not raise sabotage jobs ($before -> $(Effective $v2 'removecomputer'))"

$r = Bot "mission roll $Rolls"
Check ((Field $r "made") -gt ($Rolls / 2)) "the picker posts contracts ($(($r -split "`n")[0]))"
$g = Bot "mission gen stealfile $Company"
Check ($g -match "generated=1") "a contract can be generated for $Company"
$b = Bot "mission board"
Check ($b -match "pay=") "contracts are on the BBS"
$a = Bot "mission accept 0"
Check ($a -match "accepted=1") "a contract can be accepted ($a)"
Check ((Bot "missions") -match "pay=") "it shows in the mission list"
$c = Bot "mission gen chain:takedown"
Check ($c -match "generated=1|error") "chains are generated or reported ($c)"
Check ((Bot "mission gen nosuchmission") -match "error") "an unknown template is refused"

$null = Bot "econ step 48"
$r2 = Bot "mission roll 40"
Check ((Field $r2 "made") -gt 0) "contracts keep coming after two game days ($(($r2 -split "`n")[0]))"
Write-Host (Bot "econ summary")
if ($failed) { exit 1 }
Write-Host "missions scenario passed"
