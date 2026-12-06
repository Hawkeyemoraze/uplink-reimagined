# Send bot commands to a game started with UPLINK_BOT_DIR set, and print the reply.
#   tools\bot\bot.ps1 -Dir C:\temp\bot state "list" "click newgame"
[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(Mandatory = $true)] [string] $Dir,
    [Parameter(Mandatory = $true, ValueFromRemainingArguments = $true)] [string[]] $Commands,
    [int] $TimeoutSec = 60
)
$reply = Join-Path $Dir "reply.txt"
Remove-Item -Force $reply -ErrorAction SilentlyContinue
$tmp = Join-Path $Dir "cmd.tmp"
[IO.File]::WriteAllText($tmp, ($Commands -join "`n"))
Move-Item -Force $tmp (Join-Path $Dir "cmd.txt")
$end = (Get-Date).AddSeconds($TimeoutSec)
while (-not (Test-Path $reply)) {
    if ((Get-Date) -gt $end) { Write-Error "No reply. Is the game running with UPLINK_BOT_DIR=$Dir ?"; exit 1 }
    Start-Sleep -Milliseconds 100
}
Get-Content $reply
