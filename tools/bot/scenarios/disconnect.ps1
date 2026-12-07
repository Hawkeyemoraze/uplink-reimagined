# Disconnect scenario for a running game under bot control (docs/reimagined/BOT.md, "disconnect").
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\disconnect.ps1 -Dir C:\temp\bot
# Connects to a server, then drops the connection three ways (the command, the menu bar button, Ctrl+D). Exits 1 on the first failed check.
[CmdletBinding()]
param([Parameter(Mandatory = $true)] [string] $Dir)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
$failed = $false

Check ((Bot "disconnect") -match "not connected") "offline: disconnect says so"
foreach ($how in @("", "click", "key")) {
    $null = Bot "route 234.773.0.666 0"
    $s = Bot "disconnect status"
    Check ($s -match "connected=1") "connected before disconnect $how"
    if ($how -ne "key") { Check ($s -match "button=\d+,\d+,[1-9]\d*,\d+") "the menu bar has a Disconnect button" }
    $r = Bot "disconnect $how"
    Check ($r -match "^disconnected") "disconnect $how ends the connection"
    Check ((Bot "disconnect status") -match "connected=0") "offline afterwards ($how)"
}
if ($failed) { exit 1 }
