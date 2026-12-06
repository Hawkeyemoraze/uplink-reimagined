# Living-economy scenario for a running game under bot control (docs/reimagined/WORLDECON.md).
#   $env:UPLINK_BOT_DIR = "C:\temp\bot"; $env:UPLINK_USER_DIR = "C:\temp\bot-profile"; .\uplink.exe   (log in an agent first)
#   tools\bot\scenarios\economy.ps1 -Dir C:\temp\bot [-Company "Amazin Marketplace"] [-Days 3]
# Drives the economy only through bot commands (econ, stock) and exits 1 on the first failed check.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [string] $Company = "",
    [int] $Days = 3
)
$ErrorActionPreference = "Stop"
$bot = Join-Path $PSScriptRoot "..\bot.ps1"
function Bot([string]$cmd) { (& $bot -Dir $Dir -Raw $cmd) -join "`n" }
function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Host "ok    $what" } else { Write-Host "FAIL  $what"; $script:failed = $true }
}
function Field([string]$text, [string]$name) { if ($text -match "(?m)(?:^|\|)$name=(-?[\d.]+)") { [double]$Matches[1] } else { [double]::NaN } }
$failed = $false

$s = Bot "econ summary"
Check ($s -match "treasury_total=") "economy is running"
if ($Company -eq "") { $Company = ((Bot "econ list 1") -split "\|")[0].Trim() }
Write-Host "company: $Company"

$q = Bot "stock quote $Company"
Check ($q -match "trading=1") "$Company is trading"
$bal0 = Field (Bot "state") "balance"
$fees0 = Field $s "flow.fee"

# a fresh agent has 3000 credits: buy as many shares as that comfortably covers, up to 20
$price = Field $q "price"
$qty = [int][Math]::Min(20, [Math]::Floor($bal0 * 0.8 / [Math]::Max(1, $price)))
if ($qty -lt 1) { $qty = 1 }
$b = Bot "stock buy $Company $qty"
Check ($b -match "result=OK|result=Ok|owned=$qty") "bought $qty shares ($b)"
$p = Bot "stock portfolio"
Check ($p -match "shares=$qty") "portfolio shows the shares"
$a = Bot "stock sell $Company $qty"
Check ($a -match "owned=0") "sold them again"
Check ((Field (Bot "econ summary") "flow.fee") -gt $fees0) "broker fee counted as a money sink"

$c0 = Bot "econ company $Company"
$null = Bot "econ pay $Company 10000 ransom"
$c1 = Bot "econ company $Company"
Check ((Field $c1 "cash") -lt (Field $c0 "cash")) "a ransom payment drains the company's treasury"
$r = Bot "econ pay $Company 2000000000 ransom"
Check ($r -match "paid=(\d+)" -and [double]$Matches[1] -lt 2000000000) "an impossible demand is cut down ($r)"

$null = Bot "econ spend 5000 bill $Company"
Check ((Field (Bot "econ company $Company") "cash") -gt (Field $c1 "cash") - 2100000000) "spending flows into the treasury"

Write-Host "running $Days game days..."
$null = Bot "econ step $($Days * 24)"
$board = Bot "econ contracts 20"
Check ($board -match "pay=") "contracts are on the board"
Check ((Bot "econ news 5") -match "type=") "news is being posted"
Write-Host (Bot "econ summary")
Write-Host (Bot "econ list 8")
if ($failed) { exit 1 }
Write-Host "economy scenario passed"
