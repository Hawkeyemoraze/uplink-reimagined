# Window scenario for a running game under bot control (docs/reimagined/WINDOW_BEHAVIOUR.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\windows.ps1 -Dir C:\temp\bot
# Drives the windows only through bot commands (window, list) and exits 1 on the first failed check. Starts and ends
# with "window reset", so it does not depend on (or leave behind) a remembered layout.
[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(Mandatory = $true)] [string] $Dir
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
# The sidebar window's box from "window list": x, y, w, h (or $null)
function Settle() { Start-Sleep -Milliseconds 500 }   # the window lays itself out on the next frame; read positions only after that
function Box() {
    $line = ((Bot "window list") -split "`n") | Where-Object { $_ -match "^sidebar " } | Select-Object -First 1
    if ($line -match "box=(-?\d+),(-?\d+),(\d+),(\d+)") { return @([int]$Matches[1], [int]$Matches[2], [int]$Matches[3], [int]$Matches[4]) }
    return $null
}
# The centre of a button from "list"
function Centre([string]$name) {
    $line = ((Bot "list $name") -split "`n") | Where-Object { $_.StartsWith("$name|") } | Select-Object -First 1
    if ($line -match "\|(-?\d+),(-?\d+),(\d+),(\d+)\|") { return @([int][math]::Floor([int]$Matches[1] + [int]$Matches[3] / 2), [int][math]::Floor([int]$Matches[2] + [int]$Matches[4] / 2)) }   # whole pixels: the bot command takes integers
    return $null
}
$failed = $false

$null = Bot "window reset"
$open = Bot "window open market"
Settle
Check ($open -match "(?m)^sidebar \S+ box=.* native=1") "the Market Monitor opens and lays itself out ($open)"
$b = Box
if ($null -eq $b) { Write-Host "FAIL  no sidebar window"; exit 1 }

# Pointer shapes: move on the title, resize arrows on the edges
$t = Centre "ri_b5_title"
Check ((Bot "window cursor $($t[0]) $($t[1])") -match "cursor=move") "the title bar shows the move pointer"
Check ((Bot "window cursor $($b[0] + 1) $($b[1] + [int]($b[3] / 2))") -match "cursor=resize-ew") "the left edge shows the resize pointer"

# Moved by its title: the whole window follows, and it is laid out again where it lands
$dr = Bot "window drag $($t[0]) $($t[1]) $($t[0] - 120) $($t[1] - 30)"      # up and left: down could meet the dock zone
Settle
$m = Box
Check ([math]::Abs($m[0] - ($b[0] - 120)) -le 24 -and [math]::Abs($m[1] - ($b[1] - 30)) -le 24) "a title drag moves the window by the drag ($($b -join ',') -> $($m -join ','); title at $($t -join ','); reply: $(($dr -replace "`n", ' ').Trim()))"
Check ((Bot "window inside") -match "all inside") "every part is inside the moved window"

# Smallest and largest through the bottom-right grip
$g = Centre "riwin_grip_r"
$null = Bot "window drag $($g[0]) $($g[1]) $($g[0] - 2000) $($g[1] - 2000)"
Settle
$s = Box
Check ($s[2] -le 260 -and $s[3] -le 160) "the grip shrinks it to its smallest size ($($s -join ','))"
Check ((Bot "window inside") -match "all inside") "every part is inside the smallest window"
$t = Centre "ri_b5_title"
$null = Bot "window drag $($t[0]) $($t[1]) $($t[0] - 3000) $($t[1] - 3000)"
Settle
$c = Box
Check ($c[0] -ge 0 -and $c[1] -ge 0) "dragged past the top-left corner it stays on screen ($($c -join ','))"
$g = Centre "riwin_grip_r"
$null = Bot "window drag $($g[0]) $($g[1]) $($g[0] + 3000) $($g[1] + 3000)"
Settle
$l = Box
Check ($l[2] -gt $s[2] -and $l[3] -gt $s[3]) "the grip grows it to fill the screen ($($l -join ','))"
Check ((Bot "window inside") -match "all inside") "every part is inside the largest window"

# Kept when opened again, gone after a reset
$null = Bot "window open status"
$null = Bot "window open market"
Settle
$k = Box
Check ($k[2] -eq $l[2] -and $k[3] -eq $l[3]) "the size is kept when it opens again ($($k -join ','))"
$null = Bot "window reset"
$null = Bot "window open market"
Settle
$r = Box
Check ($r[2] -eq $b[2] -and $r[3] -eq $b[3]) "window reset brings back the default size ($($r -join ','))"

if ($failed) { exit 1 }
Write-Host "windows scenario passed"
