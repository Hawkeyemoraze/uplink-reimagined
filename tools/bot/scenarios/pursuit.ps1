# Trace-pursuit scenario for a running game under bot control (docs/reimagined/PURSUIT.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe
#   Log in an agent, then connect through at least one bounce hop to any server (worldmap), then:
#   tools\bot\scenarios\pursuit.ps1 -Dir C:\temp\bot
# Drives the trace only through the bot `trace` command and exits 1 on the first failed check.
[CmdletBinding()]
param([Parameter(Mandatory = $true)] [string] $Dir)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
$failed = $false

$r = Bot "trace"
$self = $false
if ($r -match "connected=0") {      # a bot session starts offline: connect through a three-hop bounce here, and disconnect when done
    # a server that traces the player (the public access server does not): an internal services machine, a bank or InterNIC
    $lk = @(((Bot "links") -split "`n") | Where-Object { $_ -match "^\d+\.\d+\.\d+\.\d+\|" })
    $pick = $lk | Where-Object { $_ -match "Internal Services|Bank|InterNIC" } | Select-Object -First 1
    if (-not $pick) { $pick = $lk | Select-Object -Last 1 }
    $ip = $pick -replace "\|.*$", ""
    if ($ip) { $null = Bot "route $ip 3"; $self = $true; $r = Bot "trace" }
}
Check ($r -notmatch "connected=0") "the agent is connected (connect through a bounce first)"
if ($r -match "connected=0") { exit 1 }
if (-not ($r -match "hops=(\d+)" -and [int]$Matches[1] -ge 3)) { Write-Host "skip  no bounce route to test (connect through a bounce hop first)"; if ($self) { $null = Bot "disconnect" }; exit 0 }
$hop = if ($r -match "(?m)^hop1=([^|]+)\|") { $Matches[1] } else { "" }

$tb = Bot "trace begin"
$tr = Bot "trace"
Check ($tr -match "trace=1") "the trace is running (begin: $(($tb -replace "`n", ' ').Trim()); now: $(($tr -replace "`n", ' ').Trim()))"
$null = Bot "trace compromise $hop"
Check ((Bot "trace") -match "hop1=[^|]+\|compromised\|") "hop 1 is marked compromised"
$f = if ((Bot "trace") -match "factor=([\d.]+)") { [double]$Matches[1] } else { 0 }
Check ($f -ge 0.1 -and $f -le 1.6) "the speed factor is in range ($f)"

$h0 = if ((Bot "heat") -match "feds\|([\d.]+)") { [double]$Matches[1] } else { 0 }
$null = Bot "trace respond tipoff"
$h1 = if ((Bot "heat") -match "feds\|([\d.]+)") { [double]$Matches[1] } else { 0 }
Check ($h1 -gt $h0) "a tip-off raised feds heat ($h0 -> $h1)"
$null = Bot "trace respond lockout"
Check ((Bot "trace") -match "response=lockout" -and (Bot "trace") -match "lockout_in=[1-9]") "a lockout countdown is running"

if ($self) { $null = Bot "disconnect" }
if ($failed) { exit 1 }
Write-Host "pursuit scenario passed"
