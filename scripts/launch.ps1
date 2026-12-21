<#
.SYNOPSIS
    Starts the Sweep Snipe dedicated server in brady-bunch, then game clients that connect to it.

.DESCRIPTION
    The server (and, with -Build, an editor build before it) runs in brady-bunch from brady.toml at the
    repository root: one window you can watch, and one place to stop it. The game clients are ordinary
    windows outside brady-bunch. Both run through the editor binaries, so they need the SweepSnipeEditor
    Development build, not a packaged game.

    The script returns once the clients are started. The server keeps running for more clients; stop it with
    -Stop, or by closing the brady-bunch window. If the server is already up, the script just starts clients.

    Logs: src\SweepSnipe\Saved\Logs\Server.log, Client1.log, ... and brady-events.log.

.EXAMPLE
    .\scripts\launch.ps1
    Server and one client.

.EXAMPLE
    .\scripts\launch.ps1 -Clients 2 -Build
    Builds the editor target (close the editor first), then starts the server and two clients.

.EXAMPLE
    .\scripts\launch.ps1 -Stop
    Stops the server.
#>
[CmdletBinding()]
param(
    # Number of game clients to start (0 starts only the server).
    [ValidateRange(0, 8)]
    [int] $Clients = 1,

    # Map the server loads. Takes effect when the server starts.
    [string] $Map = '/Game/Maps/Range',

    # Server port. Takes effect when the server starts.
    [int] $Port = 7777,

    # Client window size.
    [int] $ResX = 1280,
    [int] $ResY = 720,

    # Build SweepSnipeEditor Win64 Development first (the editor must be closed). Rebuilds a running server too.
    [switch] $Build,

    # Stop the server (brady-ctl down) and exit.
    [switch] $Stop,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir,

    # Folder with brady-ctl.exe and brady-bunch.exe. Found on PATH, in the install folder or the local build when omitted.
    [string] $BradyDir
)

$ErrorActionPreference = 'Stop'

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectFile = Join-Path $RepoRoot 'src\SweepSnipe\SweepSnipe.uproject'
$BradyConfig = Join-Path $RepoRoot 'brady.toml'

function Find-EngineDir {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $Candidates = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    )
    foreach ($Candidate in $Candidates) {
        if ($Candidate -and (Test-Path (Join-Path $Candidate 'Engine\Binaries\Win64\UnrealEditor.exe'))) {
            return $Candidate
        }
    }
    throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>."
}

function Find-BradyCtl {
    if ($BradyDir) {
        $Path = Join-Path $BradyDir 'brady-ctl.exe'
        if (Test-Path $Path) { return $Path }
        throw "brady-ctl.exe not found in $BradyDir."
    }
    $OnPath = Get-Command brady-ctl.exe -ErrorAction SilentlyContinue
    if ($OnPath) { return $OnPath.Source }
    foreach ($Folder in @("$env:LOCALAPPDATA\Programs\brady-bunch", 'D:\code\brady-bunch\target\release')) {
        $Path = Join-Path $Folder 'brady-ctl.exe'
        if (Test-Path $Path) { return $Path }
    }
    throw 'brady-ctl.exe not found. Install brady-bunch or pass -BradyDir <folder with brady-ctl.exe>.'
}

$BradyCtl = Find-BradyCtl

if ($Stop) {
    & $BradyCtl down $BradyConfig
    exit $LASTEXITCODE
}

if (-not $EngineDir) {
    $EngineDir = Find-EngineDir
}
$Editor = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor.exe'
if (-not (Test-Path $Editor)) {
    throw "UnrealEditor.exe not found under $EngineDir."
}

# brady.toml reads these; brady-ctl passes them on to the brady-bunch host it starts.
$env:UE_ROOT = $EngineDir
$env:SWEEPSNIPE_PROJECT = $ProjectFile
$env:SWEEPSNIPE_MAP = $Map
$env:SWEEPSNIPE_PORT = "$Port"

& $BradyCtl status $BradyConfig *> $null
$AlreadyRunning = $LASTEXITCODE -eq 0

if ($AlreadyRunning -and $Build) {
    Write-Host 'Server is running; rebuilding (stops and restarts it)...'
    & $BradyCtl run build $BradyConfig --timeout 900
}
elseif ($AlreadyRunning) {
    Write-Host 'Server is already running; waiting until it is ready...'
    & $BradyCtl wait server $BradyConfig --timeout 300
}
else {
    Write-Host "Starting the server in brady-bunch ($Map, port $Port)..."
    $Selection = if ($Build) { @() } else { @('--profile', 'nobuild') }
    & $BradyCtl up $BradyConfig @Selection --timeout 900
}
if ($LASTEXITCODE -ne 0) {
    throw "The server didn't come up (brady-ctl exit code $LASTEXITCODE). See the brady-bunch window, or: brady-ctl tail server `"$BradyConfig`""
}

$GameModule = Join-Path (Split-Path $ProjectFile) 'Binaries\Win64\UnrealEditor-SweepSnipe.dll'
if (-not (Test-Path $GameModule)) {
    throw "The game module isn't built. Run again with -Build."
}

for ($Index = 0; $Index -lt $Clients; $Index++) {
    $WinX = 40 + 60 * $Index
    $WinY = 40 + 60 * $Index
    Write-Host "Client $($Index + 1): connecting to 127.0.0.1:$Port"
    Start-Process -FilePath $Editor -ArgumentList @(
        "`"$ProjectFile`"", "127.0.0.1:$Port", '-game', '-windowed', "-ResX=$ResX", "-ResY=$ResY",
        "-WinX=$WinX", "-WinY=$WinY", '-log', "LOG=Client$($Index + 1).log", '-NoSplash'
    ) | Out-Null
}

Write-Host ''
Write-Host 'Running. Close client windows when done; stop the server with: .\scripts\launch.ps1 -Stop'
