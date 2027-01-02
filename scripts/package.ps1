<#
.SYNOPSIS
    Packages Sweep Snipe as a standalone Windows game and zips it, to send to someone.

.DESCRIPTION
    Builds, cooks and stages the game with the engine's BuildCookRun, then writes Packaged\SweepSnipe-<commit>.zip.
    Everyone in a match needs the same zip. Unreal's crash client goes with the game, to send reports to the match service.
    What those need to be readable stays here, in Symbols\<commit>: keep that for as long as anyone may have the build. See
    etc\design\crash-reports.md. Needs the .NET 11 SDK.
    The engine is found from the project's EngineAssociation in the registry unless -EngineDir is given.

.EXAMPLE
    .\scripts\package.ps1
    A Shipping build: optimized, with no console, debug drawing or log files.

.EXAMPLE
    .\scripts\package.ps1 -Configuration Development
    Slower, but with the console and logs, for tracking down a problem.

.EXAMPLE
    .\scripts\package.ps1 -Steam
    The files Steam gets, in Packaged\Steam\Windows, and no zip. upload-steam.ps1 does this itself.
#>
[CmdletBinding()]
param(
    [ValidateSet('Shipping', 'Development')]
    [string] $Configuration = 'Shipping',

    # Don't build the editor target first. Use it when the editor is open; its build must already be up to date.
    [switch] $SkipEditorBuild,

    # Package for upload to Steam: a Shipping build without steam_appid.txt, as Steam tells the game its app id.
    [switch] $Steam,

    # Don't zip it, as for testing: test-package.ps1.
    [switch] $NoZip,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'

if ($Steam -and $Configuration -ne 'Shipping') {
    throw "Steam gets Shipping builds only."
}
$AppId = & (Join-Path $PSScriptRoot 'get-steam-app-id.ps1')
& (Join-Path $PSScriptRoot 'restore-epic-content.ps1') -Check

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectDir = Join-Path $Root 'src\SweepSnipe'
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$OutputDir = Join-Path $Root "Packaged\$($Steam ? 'Steam' : $Configuration)"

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

$Source = & (Join-Path $PSScriptRoot 'get-source-id.ps1')

# Start clean, so files from an earlier build don't end up in the zip.
if (Test-Path $OutputDir) {
    Remove-Item $OutputDir -Recurse -Force
}

$UatArgs = @(
    'BuildCookRun', "-project=$ProjectFile", '-noP4', '-utf8output', '-unattended',
    '-platform=Win64', "-clientconfig=$Configuration", '-build', '-cook', '-stage', '-pak', '-iostore', '-compressed',
    '-prereqs', '-crashreporter', '-nodebuginfo', '-archive', "-archivedirectory=$OutputDir"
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

$Commit = git -C $Root rev-parse --short HEAD
if ($LASTEXITCODE -ne 0) { throw "Git can't read $Root." }
if (git -C $Root status --porcelain) {
    $Commit += '-modified'
}

# Epic's crash client takes any certificate, so anyone between a player and the service could read a report. Its settings are
# packed in with it, but those in a pak whose name ends in _P win. The root certificates are for Windows that lack the service's.
$CrashPaks = Join-Path $GameDir 'Engine\Programs\CrashReportClient\Content\Paks'
$Safer = Join-Path ([IO.Path]::GetTempPath()) "sweepsnipe-crash-client-$PID"
try {
    New-Item -ItemType Directory -Force $Safer | Out-Null
    $Settings = (Get-Content (Join-Path $EngineDir 'Engine\Programs\CrashReportClient\Config\DefaultEngine.ini')) -replace '^n\.VerifyPeer=.*', 'n.VerifyPeer=true'
    if ($Settings -notcontains 'n.VerifyPeer=true') { throw "Epic's settings for the crash client aren't as they were: n.VerifyPeer is gone." }
    Set-Content "$Safer\DefaultEngine.ini" $Settings
    Set-Content "$Safer\files.txt" @(
        "`"$Safer\DefaultEngine.ini`" `"../../../Engine/Programs/CrashReportClient/Config/DefaultEngine.ini`""
        "`"$(Join-Path $EngineDir 'Engine\Content\Certificates\ThirdParty\cacert.pem')`" `"../../../Engine/Content/Certificates/ThirdParty/cacert.pem`""
    )
    $UnrealPak = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealPak.exe'
    $Output = & $UnrealPak "$CrashPaks\CrashReportClient_0_P.pak" "-Create=$Safer\files.txt" 2>&1
    if ($LASTEXITCODE -ne 0 -or -not ($Output -match 'Added 2 files')) { throw "Packing the crash client's settings failed: $($Output | Select-Object -Last 5)" }
}
finally {
    Remove-Item $Safer -Recurse -Force -ErrorAction SilentlyContinue
}

# The crash client can't start without its own files, and says nothing then.
foreach ($File in 'Engine\Binaries\Win64\CrashReportClient.exe', 'Engine\Programs\CrashReportClient\Content\Paks\CrashReportClient.pak') {
    if (-not (Test-Path (Join-Path $GameDir $File))) { throw "The crash client isn't packaged: there's no $File." }
}
if (Get-ChildItem $GameDir -Recurse -Filter '*.pdb') { throw "There are symbols in $GameDir, which players shouldn't get." }
# Nobody should be told it's from that, then.
if ((& (Join-Path $PSScriptRoot 'get-source-id.ps1')) -ne $Source) { throw "src\SweepSnipe changed while it was being packaged. Run this again." }
$Exe = Get-ChildItem $ExeDir -Filter 'SweepSnipe*.exe' | Select-Object -First 1
$Pdb = Join-Path $ProjectDir "Binaries\Win64\$($Exe.BaseName).pdb"
$Symbols = dotnet run --project (Join-Path $Root 'src\CrashReader') --verbosity quiet -- keep (Join-Path $Root 'Symbols') $Exe.FullName $Pdb $Commit $Configuration
if ($LASTEXITCODE -ne 0) { throw "Keeping the build's symbols failed. Without them, its crash reports can't be read." }
Write-Host "Symbols: $($Symbols | Select-Object -Last 1)"
# Beside the game, not in it: test-package.ps1 reads which code this is.
Set-Content -Path (Join-Path $OutputDir 'source.txt') -Value $Source -NoNewline -Encoding ascii

if ($Steam) {
    Remove-Item (Join-Path $GameDir 'Manifest_*.txt')
    # Beside the game, not in it: upload-steam.ps1 reads which build this is.
    Set-Content -Path (Join-Path $OutputDir 'build.txt') -Value "$AppId $Commit" -NoNewline -Encoding ascii
    Write-Host "Done: $GameDir"
    return
}

# Started outside Steam, the game learns its app id from this file. Only non-Shipping builds write it themselves.
Set-Content -Path (Join-Path $ExeDir 'steam_appid.txt') -Value "$AppId" -NoNewline -Encoding ascii

if ($NoZip) {
    Write-Host "Done: $GameDir"
    return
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
