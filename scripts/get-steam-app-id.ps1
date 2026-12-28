<#
.SYNOPSIS
    Prints the game's Steam app id, for the other scripts.

.DESCRIPTION
    SteamDevAppId in src\SweepSnipe\Config\DefaultEngine.ini is the one place it's set. 480 is Valve's test app.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$Ini = Join-Path $PSScriptRoot '..\src\SweepSnipe\Config\DefaultEngine.ini'
if ((Get-Content $Ini -Raw) -notmatch '(?m)^SteamDevAppId=([1-9]\d*)\s*$') {
    throw "SteamDevAppId isn't set in DefaultEngine.ini."
}
[int] $Matches[1]
