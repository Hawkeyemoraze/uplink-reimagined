# Rivals screen scenario for a running game under bot control (docs/reimagined/RIVALGOALS.md, "Rivals screen").
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\rivalsui.ps1 -Dir C:\temp\bot [-Company "Amazin Marketplace"]
# Drives the screen only through bot commands (rivals, econ) and exits 1 on the first failed check. Forces its own
# trails, so it does not depend on what the world or the other scenarios left behind.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [string] $Company = ""
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Rows([string]$text, [string]$kind) { @(($text -split "`n") | Where-Object { $_ -match "^$kind\|" }) }
$failed = $false

$s = Bot "rivals screen open"
Check ($s -match "(?m)^screen\|open=1") "the Rivals screen opens"
Check ((Rows $s "rival").Count -eq 4) "it lists the four rivals"
if ($Company -eq "") { $Company = ((Bot "econ list 1") -split "\|")[0].Trim() }
Write-Host "company: $Company"

# 1. A raid leaves a trail; make it a lead and follow it from the screen.
$null = Bot "rivals goal GLASSWREN hit $Company"
$null = Bot "rivals step 14"
$t = Bot "rivals traces"
$idx = $null
foreach ($line in ($t -split "`n")) { if ($line -match [regex]::Escape("|$Company|") -and $line -match "^(\d+)\|GLASSWREN\|") { $idx = $Matches[1] } }   # the last -match fills $Matches
Check ($null -ne $idx) "GLASSWREN's raid on $Company left a trail"
if ($null -ne $idx) {
    $row = (Rows (Bot "rivals screen") "trail") | Where-Object { $_ -match "^trail\|$idx\|" }
    $already = [bool]($row -match "in your links")      # an informant may have handed it over already
    if (-not $already) {
        $null = Bot "rivals strength $idx 15"
        Check ((Bot "rivals trail $idx") -match "too cold") "a cold trail cannot be followed"
        Check ([bool](((Rows (Bot "rivals screen") "trail") | Where-Object { $_ -match "^trail\|$idx\|" }) -match "\|Unknown\|")) "a cold trail does not name the rival"
        $null = Bot "rivals strength $idx 65"
        $row = (Rows (Bot "rivals screen") "trail") | Where-Object { $_ -match "^trail\|$idx\|" }
        Check ($row -match "\|GLASSWREN\|" -and $row -match "follow=1") "a clear trail names GLASSWREN and can be followed ($row)"
        $f = Bot "rivals trail $idx"
        Check ($f -match "gateway=") "following it hands over the gateway ($f)"
    }
    $row = (Rows (Bot "rivals screen") "trail") | Where-Object { $_ -match "^trail\|$idx\|" }
    Check ($row -match "in your links" -and $row -match "follow=0") "the trail now leads into your links ($row)"
    $gw = (Rows (Bot "rivals screen") "rival") | Where-Object { $_ -match "^rival\|GLASSWREN\|" }
    Check ($gw -match "intel=(target|full)") "GLASSWREN's goal is known after a recent clear trail ($gw)"
}

# 2. A frame against the player: locate the server with the forged log.
$null = Bot "rivals hit $Company"
$null = Bot "rivals goal MOTHLEDGER frame $Company"
$null = Bot "rivals step 10"
$frames = Rows (Bot "rivals screen") "frame"
$live = $frames | Where-Object { $_ -match "Forged log live" } | Select-Object -First 1
Check ($null -ne $live) "a live frame shows on the screen (frames: $(($frames -join ' ; ')); company: $Company)"
if ($live -and $live -match "^frame\|(\d+)\|") {
    $fi = $Matches[1]
    if ($live -match "locate=1") {
        $l = Bot "rivals locate $fi"
        Check ($l -match "server=") "Locate puts the server in your links ($l)"
    }
    $after = (Rows (Bot "rivals screen") "frame") | Where-Object { $_ -match "^frame\|$fi\|" }
    Check ($after -match "linked=1" -and $after -match "locate=0") "the frame's server is in your links ($after)"
}

$s = Bot "rivals screen close"
Check ($s -match "(?m)^screen\|open=0") "the Rivals screen closes"
if ($failed) { exit 1 }
Write-Host "rivals screen scenario passed"
