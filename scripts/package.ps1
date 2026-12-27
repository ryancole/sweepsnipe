<#
.SYNOPSIS
    Packages Sweep Snipe as a standalone Windows game and zips it, to send to someone.

.DESCRIPTION
    Builds, cooks and stages the game with the engine's BuildCookRun, then writes Packaged\SweepSnipe-<commit>.zip.
    Everyone in a match needs the same zip.
    The engine is found from the project's EngineAssociation in the registry unless -EngineDir is given.

.EXAMPLE
    .\scripts\package.ps1
    A Shipping build: optimized, with no console, debug drawing or log files.

.EXAMPLE
    .\scripts\package.ps1 -Configuration Development
    Slower, but with the console and logs, for tracking down a problem.
#>
[CmdletBinding()]
param(
    [ValidateSet('Shipping', 'Development')]
    [string] $Configuration = 'Shipping',

    # Don't build the editor target first. Use it when the editor is open; its build must already be up to date.
    [switch] $SkipEditorBuild,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'

& (Join-Path $PSScriptRoot 'restore-epic-content.ps1') -Check

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectDir = Join-Path $Root 'src\SweepSnipe'
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$OutputDir = Join-Path $Root "Packaged\$Configuration"

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) {
        throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>."
    }
}
$RunUat = Join-Path $EngineDir 'Engine\Build\BatchFiles\RunUAT.bat'
if (-not (Test-Path $RunUat)) {
    throw "RunUAT.bat not found under $EngineDir."
}

# Start clean, so files from an earlier build don't end up in the zip.
if (Test-Path $OutputDir) {
    Remove-Item $OutputDir -Recurse -Force
}

$UatArgs = @(
    'BuildCookRun', "-project=$ProjectFile", '-noP4', '-utf8output', '-unattended',
    '-platform=Win64', "-clientconfig=$Configuration", '-build', '-cook', '-stage', '-pak', '-iostore', '-compressed',
    '-prereqs', '-nodebuginfo', '-archive', "-archivedirectory=$OutputDir"
)
if ($SkipEditorBuild) {
    $UatArgs += '-nocompileeditor'
}
& $RunUat @UatArgs
if ($LASTEXITCODE -ne 0) {
    throw "Packaging failed (exit code $LASTEXITCODE)."
}

$GameDir = Join-Path $OutputDir 'Windows'
$ExeDir = Join-Path $GameDir 'SweepSnipe\Binaries\Win64'
if (-not (Test-Path $ExeDir)) {
    throw "The packaged game isn't where it was expected: $ExeDir"
}

# Started outside Steam, the game learns its app id from this file. Only non-Shipping builds write it themselves.
$EngineIni = Get-Content (Join-Path $ProjectDir 'Config\DefaultEngine.ini') -Raw
if ($EngineIni -notmatch '(?m)^SteamDevAppId=(\d+)') {
    throw "SteamDevAppId isn't set in DefaultEngine.ini."
}
Set-Content -Path (Join-Path $ExeDir 'steam_appid.txt') -Value $Matches[1] -NoNewline -Encoding ascii

$Commit = git -C $Root rev-parse --short HEAD
if (git -C $Root status --porcelain) {
    $Commit += '-modified'
}
$Suffix = if ($Configuration -eq 'Shipping') { '' } else { "-$Configuration" }
$Zip = Join-Path $Root "Packaged\SweepSnipe-$Commit$Suffix.zip"
if (Test-Path $Zip) {
    Remove-Item $Zip -Force
}
Write-Host "Zipping..."
# tar, not Compress-Archive, which is slow and can fail on files over 2 GB.
& "$env:SystemRoot\System32\tar.exe" -a -c -f $Zip -C $OutputDir --exclude 'Manifest_*.txt' 'Windows'
if ($LASTEXITCODE -ne 0) {
    throw "Zipping failed (exit code $LASTEXITCODE)."
}
Write-Host ("Done: {0} ({1:N0} MB)" -f $Zip, ((Get-Item $Zip).Length / 1MB))
