# Rival-goals scenario for a running game under bot control (docs/reimagined/RIVALGOALS.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\rivals.ps1 -Dir C:\temp\bot [-Company "Amazin Marketplace"] [-Days 30]
# Drives the rivals only through bot commands (rivals, econ) and exits 1 on the first failed check.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [string] $Company = "",
    [int] $Days = 30
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|\|)$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

$list = Bot "rivals list"
Check ($list -match "GLASSWREN" -and $list -match "BRUTECHOIR" -and $list -match "MOTHLEDGER" -and $list -match "NULLSAINT") "four named rivals are listed"
if ($Company -eq "") { $Company = ((Bot "econ list 1") -split "\|")[0].Trim() }
Write-Host "company: $Company"

# 1. A raid: the victim's treasury pays, the rival earns, a trace is left.
$paid0 = Field (Bot "econ summary") "flow.other"       # a raid is paid through the economy's "other" flow; cash also regrows with income, so do not compare it
$money0 = Field ((($list -split "`n") | Where-Object { $_ -match "^GLASSWREN" }) -join "") "money"
$null = Bot "rivals goal GLASSWREN hit $Company"
$null = Bot "rivals step 14"
$l1 = Bot "rivals list"
Check ($l1 -match "completed=([1-9]\d*)") "a goal was finished"
Check ((Field (Bot "econ summary") "flow.other") -gt $paid0) "the victim's treasury paid for the raid"
Check ((Bot "rivals traces") -match $Company) "the raid left a trace on $Company"

# 2. The player hits a company; rivals follow the footprints and one frames the player.
$null = Bot "rivals hit $Company"
Check ((Bot "rivals hunts") -match "hunted=1") "the hit is remembered as a hunt"
$null = Bot "rivals goal MOTHLEDGER frame $Company"
$null = Bot "rivals goal NULLSAINT shadow $Company"
$null = Bot "rivals step 10"
$t = Bot "rivals traces"
Check ($t -match "framed=1\|logged=1") "a forged log now points at the player"
$heat = Bot "heat"
Check ($heat -match "corp") "the frame shows in corporate heat"

# 3. Scrub it like a Log Deleter would; heat is given back.
$idx = if ($t -match "(?m)^(\d+)\|[^|]+\|[^|]+\|day=\d+\|strength=\d+\|framed=1\|logged=1") { $Matches[1] } else { "0" }
$s = Bot "rivals scrub $idx"
Check ($s -match "scrubbed=1") "the forged log was deleted and the frame scrubbed ($s)"

# 4. Follow a trace to the rival's gateway.
$f = Bot "rivals follow $idx"
Check ($f -match "gateway=") "following the trace reveals a gateway ($f)"

# 5. Let them run on their own.
$done0 = Field (Bot "rivals list") "completed"
Write-Host "running $Days game days..."
$null = Bot "rivals step $Days"
$l2 = Bot "rivals list"
Check ((Field $l2 "completed") -ge $done0 + 3) "rivals set and finished goals on their own"
Write-Host $l2
Write-Host (Bot "rivals traces")
if ($failed) { exit 1 }
Write-Host "rivals scenario passed"
