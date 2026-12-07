# Software-balance scenario for a running game under bot control (docs/reimagined/SOFTWARE.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe
#   Log in an agent with enough money (cheat or play), then: tools\bot\scenarios\swbalance.ps1 -Dir C:\temp\bot
# Checks the shop lists the five new versions at the agreed prices, buys them through the bot `buy` command
# and confirms they arrive. Exits 1 on the first failed check.
[CmdletBinding()]
param([Parameter(Mandatory = $true)] [string] $Dir)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
$failed = $false

$shop = Bot "shop"
$want = @(
    @("Password_Breaker", 2, 3000), @("Password_Breaker", 3, 6500), @("Password_Breaker", 4, 12000),
    @("Trace_Tracker", 5, 6000), @("Gateway_Scan", 2, 4000), @("Log_Modifier", 3, 10000), @("Log_UnDeleter", 2, 9000))
foreach ($w in $want) {
    $name = $w[0]; $ver = $w[1]; $cost = $w[2]
    Check ($shop -match "$name\D{1,6}$ver\b[^\n]*\b$cost\b" -or $shop -match "$name[^\n]*v$ver[^\n]*$cost") "shop lists $name V$ver at $cost"
}
foreach ($w in $want) {
    $r = Bot "buy $($w[0]) $($w[1])"
    Check ($r -notmatch "(?i)error|cannot|not enough|unknown") "bought $($w[0]) V$($w[1]) ($($r.Trim()))"
    # the gateway has limited memory: free the file again so the next purchase has room
    $d = Bot "drop $($w[0])"
    Check ($d -match "dropped=1") "dropped $($w[0]) to free memory ($($d.Trim()))"
}
if ($failed) { exit 1 }
Write-Host "swbalance scenario passed"
