<#
.SYNOPSIS
    Packages the game and uploads it to Steam.

.DESCRIPTION
    Uploads with Valve's steamcmd, which is in the Steamworks SDK: sdk\tools\ContentBuilder\builder\steamcmd.exe. It's
    looked for in -SteamCmd, the environment variable STEAMCMD, then the PATH.
    steamcmd itself asks for the account's password and Steam Guard code the first time, and remembers the login.

    The build is described as its commit, so that it's clear which server goes with it: everyone in a match, and the
    server, must be built from the same one. So there must be no uncommitted changes.

    Uploading alone gives the build to nobody. -Branch gives it to that beta branch, which must exist. Players get what's
    on the default branch, and only Steamworks can change that: App Admin, SteamPipe, Builds. See etc\design\steam.md.

.EXAMPLE
    .\scripts\upload-steam.ps1 -Account sweepsnipe_build -Branch testing

.EXAMPLE
    .\scripts\upload-steam.ps1 -Account sweepsnipe_build -SkipPackage -WhatIf
    Checks what was packaged last, writes Steam's build script and shows the command, but uploads nothing.
#>
[CmdletBinding()]
param(
    # The Steam account that uploads. Best one of its own, which may only edit the app's metadata and publish its changes.
    [Parameter(Mandatory)]
    [ValidatePattern('^\w+$')]
    [string] $Account,

    # Beta branch to put the build on. Without it, the build waits in Steamworks.
    [ValidatePattern('^[\w.-]+$')]
    [string] $Branch,

    # Depot the files go in. Steamworks numbers an app's first one after the app; look there if it's another.
    [int] $DepotId,

    [string] $SteamCmd,

    # Upload what's in Packaged\Steam already, from this commit.
    [switch] $SkipPackage,

    # As for package.ps1.
    [switch] $SkipEditorBuild,
    [string] $EngineDir,

    [switch] $WhatIf
)

$ErrorActionPreference = 'Stop'

if ($Branch -in 'default', 'public') {
    throw "Steam doesn't let a script change the default branch. Upload, then set the build live in Steamworks."
}
$AppId = & (Join-Path $PSScriptRoot 'get-steam-app-id.ps1')
if ($AppId -eq 480) {
    throw "The app id is still 480, Valve's test app. Set SteamDevAppId in DefaultEngine.ini to the game's own."
}
if (-not $DepotId) {
    $DepotId = $AppId + 1
}

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Commit = git -C $Root rev-parse --short HEAD
if ($LASTEXITCODE -ne 0) { throw "Git can't read $Root." }
if ((git -C $Root status --porcelain) -and -not $WhatIf) {
    throw "There are uncommitted changes. Commit them first, so that a server can be built to match."
}

if (-not $SteamCmd) {
    $SteamCmd = $env:STEAMCMD ? $env:STEAMCMD : (Get-Command steamcmd -ErrorAction SilentlyContinue).Source
}
if (-not $WhatIf -and -not ($SteamCmd -and (Test-Path $SteamCmd -PathType Leaf))) {
    throw "Couldn't find steamcmd.exe. Get the SDK from https://partner.steamgames.com/downloads/list and pass -SteamCmd."
}

$OutputDir = Join-Path $Root 'Packaged\Steam'
if (-not $SkipPackage) {
    $Package = @{ Steam = $true; SkipEditorBuild = $SkipEditorBuild }
    if ($EngineDir) { $Package.EngineDir = $EngineDir }
    & (Join-Path $PSScriptRoot 'package.ps1') @Package
}

$GameDir = Join-Path $OutputDir 'Windows'
$BuildFile = Join-Path $OutputDir 'build.txt'
if (-not (Test-Path $BuildFile) -or -not (Test-Path (Join-Path $GameDir 'SweepSnipe.exe'))) {
    throw "There's no packaged game in $OutputDir. Run without -SkipPackage."
}
$Build = Get-Content $BuildFile -Raw
if ($Build -ne "$AppId $Commit" -and -not $WhatIf) {
    throw "What's packaged is '$Build' (app id and commit), not '$AppId $Commit'. Run without -SkipPackage."
}
if (Get-ChildItem $GameDir -Recurse -Filter 'steam_appid.txt') {
    throw "steam_appid.txt is in $GameDir. With it, the game doesn't check that Steam started it."
}

# Steam's build script. Backslashes are doubled in this format.
function ConvertTo-Vdf([string] $Text) { '"' + $Text.Replace('\', '\\') + '"' }
$Script = Join-Path $OutputDir 'app_build.vdf'
Set-Content -Path $Script -Encoding utf8NoBOM -Value @"
"AppBuild"
{
	"AppID" "$AppId"
	"Desc" $(ConvertTo-Vdf ($Build -split ' ')[1])
	"ContentRoot" $(ConvertTo-Vdf "$GameDir\")
	"BuildOutput" $(ConvertTo-Vdf "$OutputDir\output\")
	"SetLive" "$Branch"
	"Depots"
	{
		"$DepotId"
		{
			"FileMapping"
			{
				"LocalPath" "*"
				"DepotPath" "."
				"recursive" "1"
			}
		}
	}
}
"@

$Arguments = '+login', $Account, '+run_app_build', $Script, '+quit'
if ($WhatIf) {
    Get-Content $Script
    Write-Host "Would run: $($SteamCmd ? $SteamCmd : 'steamcmd.exe') $Arguments"
    return
}
& $SteamCmd @Arguments
if ($LASTEXITCODE -ne 0) {
    throw "Uploading failed (exit code $LASTEXITCODE). Its logs are in $OutputDir\output."
}
Write-Host "Uploaded $Commit to app $AppId$($Branch ? ", on the branch $Branch" : ', on no branch yet')."
Write-Host "Its server: .\scripts\server\build.ps1, then .\scripts\server\deploy.ps1 -Tag $Commit"
