<#
.SYNOPSIS
    Launches a Sweep Snipe dedicated server and game clients that connect to it, for local testing.

.DESCRIPTION
    Runs the project through the editor binary (UnrealEditor.exe -server / -game), so it needs the
    SweepSnipeEditor Development build, not a packaged game. Each process opens its own log window and writes
    src\SweepSnipe\Saved\Logs\Server.log, Client1.log, and so on.
    The engine is found from the project's EngineAssociation in the registry unless -EngineDir is given.

.EXAMPLE
    .\scripts\launch.ps1 -Map Drydock
    One server and one client.

.EXAMPLE
    .\scripts\launch.ps1 -Map Drydock -Clients 2 -Build
    Builds the editor target first, then starts a server and two clients.

.EXAMPLE
    .\scripts\launch.ps1 -Duel -Map Drydock
    A 1v1 duel with two clients. It starts once both are ready in the lobby (Enter).

.EXAMPLE
    .\scripts\launch.ps1 -Duel -Map Drydock -Bots 1 -BotDifficulty Hard
    A duel against a bot: one client.

.EXAMPLE
    .\scripts\launch.ps1 -Duel -Map Drydock -Bots 3v4
    Four against four, with one human on the first team.

.EXAMPLE
    .\scripts\launch.ps1 -Roam -Map Spillway
    Alone on a map, to look around and test it.

.EXAMPLE
    .\scripts\launch.ps1 -Menu
    The game as a player starts it: one client at the main menu and no server. -Clients 2 opens two, to host and join.
    Hosting needs the match service: scripts\server\run-service.ps1.

.EXAMPLE
    .\scripts\launch.ps1 -Duel -Map Drydock -Bots 1 -RecordReplays
    Records the duel. A match is complete once everyone is back in the lobby. Then watch it: .\scripts\launch.ps1 -Replay latest
#>
[CmdletBinding()]
param(
    # Number of game clients to start (0 starts only the server).
    [ValidateRange(0, 8)]
    [int] $Clients = 1,

    # Map the server loads, such as Drydock or /Game/Maps/Drydock. Needed unless -Menu.
    [string] $Map,

    [int] $Port = 7777,

    # Client window size.
    [int] $ResX = 1280,
    [int] $ResY = 720,

    # Build SweepSnipeEditor Win64 Development before launching (the editor must be closed).
    [switch] $Build,

    # Play a duel: two clients unless -Clients says otherwise, or one with -Bots.
    [switch] $Duel,

    # Run around the map with no lobby, score or end: the base game mode, not the map's own.
    [switch] $Roam,

    # Bots the server keeps in the match, as far as there's room: how many, or how many on each team, as in 3v4.
    [ValidatePattern('^\d{1,2}(v\d)?$')]
    [string] $Bots = '0',

    [ValidateSet('Easy', 'Normal', 'Hard')]
    [string] $BotDifficulty = 'Normal',

    # Bots that only walk about: they never notice anyone. A shot still brings them to where it was fired. For listening.
    [switch] $PeacefulBots,

    # Have the server record each match into src\SweepSnipe\Saved\Demos, bots or not. Watch one with -Replay.
    [switch] $RecordReplays,

    # Watch a recorded match instead: its name, or 'latest'. No server.
    [string] $Replay,

    # Start clients at the main menu, with no server.
    [switch] $Menu,

    # The match service clients at the menu ask, such as the one deploy.ps1 puts on Azure. This machine's when omitted.
    [string] $MatchService,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'

& (Join-Path $PSScriptRoot 'restore-epic-content.ps1') -Check

if ($Duel) {
    if (-not $PSBoundParameters.ContainsKey('Clients')) { $Clients = if ($Bots -ne '0') { 1 } else { 2 } }
}
if ($Replay) {
    $Menu = $true
    $Clients = 1
    $Demos = Get-ChildItem (Join-Path $PSScriptRoot '..\src\SweepSnipe\Saved\Demos') -Filter *.replay -ErrorAction SilentlyContinue | Where-Object Length -gt 0 | Sort-Object LastWriteTime
    if ($Replay -eq 'latest' -and $Demos) { $Replay = $Demos[-1].BaseName }
    if ($Replay -notin $Demos.BaseName) { throw "There's no replay '$Replay'. Replays: $($Demos.BaseName -join ', ')" }
}
if (-not $Menu) {
    $MapsDir = Join-Path $PSScriptRoot '..\src\SweepSnipe\Content\Maps'
    $Name = $Map -replace '^/Game/Maps/', ''
    if (-not $Name -or -not (Test-Path (Join-Path $MapsDir "$Name.umap"))) {
        $Known = (Get-ChildItem $MapsDir -Filter *.umap | Where-Object BaseName -ne 'MainMenu').BaseName -join ', '
        throw "$(if ($Name) { "There's no map '$Map'." } else { 'Name a map with -Map.' }) Maps: $Known."
    }
    $Map = "/Game/Maps/$Name"
}
if ($Roam) { $Map += '?game=/Script/SweepSnipeMatch.SweepSnipeGameMode' }
if ($Bots -ne '0') { $Map += "?Bots=$Bots`?BotDifficulty=$BotDifficulty" }

$ProjectFile = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe\SweepSnipe.uproject')).Path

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

if (-not $EngineDir) {
    $EngineDir = Find-EngineDir
}
$Editor = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor.exe'
if (-not (Test-Path $Editor)) {
    throw "UnrealEditor.exe not found under $EngineDir."
}

if ($Build) {
    $BuildBat = Join-Path $EngineDir 'Engine\Build\BatchFiles\Build.bat'
    Write-Host "Building SweepSnipeEditor Win64 Development..."
    & $BuildBat SweepSnipeEditor Win64 Development "-Project=$ProjectFile" -WaitMutex
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed (exit code $LASTEXITCODE)."
    }
}

$GameModule = Join-Path (Split-Path $ProjectFile) 'Binaries\Win64\UnrealEditor-SweepSnipe.dll'
if (-not (Test-Path $GameModule)) {
    throw "The game module isn't built. Run again with -Build."
}

# The editor binary also loads the editor's MCP plugin, whose server would try the port the open editor
# already holds and log errors. These processes don't need it, so don't let it auto-start.
$NoMcpServer = '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'

# Joining by address doesn't need Steam. From the menu it's left on, for invites.
$SteamArgs = if ($Menu) { @() } else { @('-nosteam') }
$ServiceArgs = if ($MatchService) { @("-MatchService=$MatchService") } else { @() }
$BotArgs = if ($PeacefulBots) { @("`"-ini:Game:[/Script/SweepSnipeMatch.SweepSnipeMatchSettings]:$($BotDifficulty)Bot=(ReactionSeconds=1000000,GrenadeChance=0)`"") } else { @() }
$RecordArgs = if ($RecordReplays) { @('-RecordReplays') } else { @() }
$ReplayArgs = if ($Replay) { @("-Replay=$Replay") } else { @() }

Write-Host "Engine:  $EngineDir"
$Server = $null
if (-not $Menu) {
    Write-Host "Server:  $Map on port $Port"
    $Server = Start-Process -FilePath $Editor -PassThru -ArgumentList (@(
        "`"$ProjectFile`"", $Map, '-server', '-log', 'LOG=Server.log', "-port=$Port", '-NoSplash', '-Unattended', $NoMcpServer, '-nosteam'
    ) + $RecordArgs + $BotArgs)

    # Give the server a head start so clients don't time out while it loads the map.
    if ($Server.WaitForExit(5000)) { throw "The server ended right away (exit code $($Server.ExitCode)). See src\SweepSnipe\Saved\Logs\Server.log." }
}

$ClientProcesses = @()
for ($Index = 0; $Index -lt $Clients; $Index++) {
    $WinX = 40 + 60 * $Index
    $WinY = 40 + 60 * $Index
    # Named explicitly: without a map or address the engine opens the default map, which is the menu.
    $Target = if ($Menu) { '/Game/Maps/MainMenu' } else { "127.0.0.1:$Port" }
    Write-Host "Client $($Index + 1): $Target"
    $ClientProcesses += Start-Process -FilePath $Editor -PassThru -ArgumentList (@(
        "`"$ProjectFile`"", $Target, '-game', '-windowed', "-ResX=$ResX", "-ResY=$ResY",
        "-WinX=$WinX", "-WinY=$WinY", '-log', "LOG=Client$($Index + 1).log", '-NoSplash', $NoMcpServer
    ) + $SteamArgs + $ServiceArgs + $ReplayArgs)
}

Write-Host ""
Write-Host "Running. Close the client windows when done; press Enter here to stop everything."
[void] (Read-Host)

foreach ($Process in @($ClientProcesses) + $Server) {
    if ($Process -and -not $Process.HasExited) {
        Stop-Process -Id $Process.Id -Force
    }
}
Write-Host "Stopped."
