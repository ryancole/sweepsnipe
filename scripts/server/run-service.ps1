<#
.SYNOPSIS
    Runs the match service in Docker on this machine: the game's "Host a game" then starts servers here.

.DESCRIPTION
    Builds src\MatchService into an image and starts it as the container sweepsnipe-match-service, replacing one that's
    already running. Matches in progress aren't affected. Needs the .NET 11 SDK and a server image from build.ps1.
    Whoever can reach the service can start servers, up to -MaxServers.
    Its servers let anyone in, without checking who they are on Steam, unless you use -Stats.

    With -Stats it records matches in the database SweepSnipe of this machine's SQL Server, which it creates if need be,
    signed in as you. The service gets a login of its own there, sweepsnipe-service, with a new password each time. SQL
    Server must allow SQL Server logins as well as Windows ones, and have TCP/IP enabled.
    It also needs a Steam Web API key, as stats belong to Steam accounts: https://steamcommunity.com/dev/apikey while the
    game uses Valve's test app, and a publisher's key once it has its own (etc\design\steam.md).
    It asks for one, or takes it from the environment variable STEAM_WEB_API_KEY. Hosting and joining then need Steam.
    Replays of those matches, and crash reports of games that send them here, are kept in Azurite, Microsoft's stand-in for Azure's storage: the container
    sweepsnipe-storage, with a volume of the same name, on port 10000. It gets a new key each time.

    See what it does:  docker logs -f sweepsnipe-match-service
    Stop it:           docker rm -f sweepsnipe-match-service sweepsnipe-storage

.EXAMPLE
    .\scripts\server\run-service.ps1
    For this machine only.

.EXAMPLE
    .\scripts\server\run-service.ps1 -PublicHost 192.168.1.20
    For the local network. Other players start the game with -MatchService=http://192.168.1.20:8080
#>
[CmdletBinding()]
param(
    # This machine's address, as players reach it.
    [string] $PublicHost = '127.0.0.1',

    [int] $Port = 8080,

    [string] $ServerImage = 'sweepsnipe-server:latest',

    [ValidateRange(1, 64)]
    [int] $MaxServers = 4,

    # Seconds until a server without players ends.
    [int] $EmptyExitSeconds = 120,

    # Record matches, and check who players are on Steam.
    [switch] $Stats,

    # The SQL Server on this machine to record them in: localhost, or localhost\<instance>.
    [string] $SqlServer = 'localhost'
)

$ErrorActionPreference = 'Stop'

$Name = 'sweepsnipe-match-service'
$StorageName = 'sweepsnipe-storage'
# The usual one: with another, Azure's library misreads its address.
$StoragePort = 10000
docker image inspect $ServerImage --format '{{.Id}}' | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "There's no image $ServerImage. Run scripts\server\build.ps1 first."
}

$StatsArguments = @()
if ($Stats) {
    $Database = 'SweepSnipe'
    $Login = 'sweepsnipe-service'

    function Invoke-Sql([string] $Catalog, [string] $Sql) {
        $Connection = [System.Data.SqlClient.SqlConnection]::new("Server=$SqlServer;Database=$Catalog;Integrated Security=true;TrustServerCertificate=true;Pooling=false")
        try {
            $Connection.Open()
            $Command = $Connection.CreateCommand()
            $Command.CommandText = $Sql
            $Command.ExecuteScalar()
        }
        finally {
            $Connection.Dispose()
        }
    }

    if ((Invoke-Sql master "SELECT CONVERT(int, SERVERPROPERTY('IsIntegratedSecurityOnly'))") -eq 1) {
        throw "$SqlServer only takes Windows logins. Allow SQL Server logins too (Management Studio: the server's Properties, Security), then restart SQL Server."
    }
    # 1434 is for administrators only.
    $SqlPort = Invoke-Sql master "SELECT MIN(port) FROM sys.dm_tcp_listener_states WHERE type_desc = 'TSQL' AND state_desc = 'ONLINE' AND port <> 1434"
    if ($SqlPort -isnot [int]) {
        throw "$SqlServer doesn't take TCP connections, which the service in its container needs. Enable TCP/IP (SQL Server Configuration Manager: SQL Server Network Configuration), then restart SQL Server."
    }

    $SteamKey = $env:STEAM_WEB_API_KEY ? $env:STEAM_WEB_API_KEY : (Read-Host -MaskInput 'Steam Web API key')
    if ($SteamKey -notmatch '^[0-9A-Fa-f]{32}$') { throw "That isn't a Steam Web API key: it has 32 hexadecimal digits." }

    # Creates the database if need be, and applies the migrations it doesn't have yet.
    Push-Location (Join-Path $PSScriptRoot '..\..')
    try {
        dotnet tool restore --verbosity quiet | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Getting dotnet ef failed (exit code $LASTEXITCODE)." }
        dotnet ef database update --project src\MatchService --connection "Server=$SqlServer;Database=$Database;Integrated Security=true;TrustServerCertificate=true"
        if ($LASTEXITCODE -ne 0) { throw "Updating the database failed (exit code $LASTEXITCODE)." }
    }
    finally {
        Pop-Location
    }
    # A new password each time, so there's none to keep. The service may do the same as on Azure.
    $Password = "Aa1-$([guid]::NewGuid())"
    Invoke-Sql $Database @"
IF SUSER_ID('$Login') IS NULL CREATE LOGIN [$Login] WITH PASSWORD = '$Password', DEFAULT_DATABASE = [$Database];
ELSE ALTER LOGIN [$Login] WITH PASSWORD = '$Password';
IF USER_ID('$Login') IS NULL CREATE USER [$Login] FOR LOGIN [$Login];
GRANT SELECT, INSERT ON dbo.Matches TO [$Login];
GRANT SELECT, INSERT ON dbo.MatchPlayers TO [$Login];
GRANT SELECT, INSERT, UPDATE ON dbo.Players TO [$Login];
GRANT SELECT, INSERT, UPDATE ON dbo.Replays TO [$Login];
GRANT SELECT, INSERT, DELETE ON dbo.Clips TO [$Login];
GRANT SELECT, INSERT, UPDATE ON dbo.PlayRegions TO [$Login];
"@ | Out-Null
    $StatsArguments = '--env', 'Stats__ConnectionString', '--env', 'Steam__ApiKey', '--env', "Steam__AppId=$(& (Join-Path $PSScriptRoot '..\get-steam-app-id.ps1'))",
        '--env', "Docker__ServiceUrl=http://host.docker.internal:$Port",
        '--env', 'Replays__ConnectionString', '--env', 'Crashes__ConnectionString', '--env', "Replays__PlayerUrl=http://${PublicHost}:$StoragePort"
}

if ($Stats) {
    & (Join-Path $PSScriptRoot 'get-places.ps1')
}
dotnet publish (Join-Path $PSScriptRoot '..\..\src\MatchService') --nologo --verbosity quiet --os linux --arch x64 /t:PublishContainer
if ($LASTEXITCODE -ne 0) {
    throw "Building the match service failed (exit code $LASTEXITCODE)."
}

if (docker ps --all --quiet --filter "name=^$Name$") {
    docker rm --force $Name | Out-Null
}
$Bind = if ($PublicHost -in '127.0.0.1', 'localhost') { '127.0.0.1' } else { '0.0.0.0' }
if ($Stats) {
    # Servers and players use it too, with links the service gives them.
    if (docker ps --all --quiet --filter "name=^$StorageName$") {
        docker rm --force $StorageName | Out-Null
    }
    $StorageKey = [Convert]::ToBase64String([System.Security.Cryptography.RandomNumberGenerator]::GetBytes(64))
    $env:AZURITE_ACCOUNTS = "sweepsnipe:$StorageKey"
    docker run --detach --name $StorageName --publish "${Bind}:${StoragePort}:10000" --volume "${StorageName}:/data" --env AZURITE_ACCOUNTS `
        mcr.microsoft.com/azure-storage/azurite azurite-blob --blobHost 0.0.0.0 --location /data --silent | Out-Null
    $Failed = $LASTEXITCODE
    $env:AZURITE_ACCOUNTS = $null
    if ($Failed -ne 0) {
        throw "Starting the storage for replays failed (exit code $Failed)."
    }
}
# Root in its container, to use Docker's socket. That amounts to full control of Docker, so keep the service private.
if ($Stats) {
    # Through the environment, as other programs can see a command line.
    $env:Stats__ConnectionString = "Server=host.docker.internal,$SqlPort;Database=$Database;User Id=$Login;Password=$Password;TrustServerCertificate=true"
    $env:Steam__ApiKey = $SteamKey
    $env:Crashes__ConnectionString = $env:Replays__ConnectionString = "DefaultEndpointsProtocol=http;AccountName=sweepsnipe;AccountKey=$StorageKey;BlobEndpoint=http://host.docker.internal:$StoragePort/sweepsnipe"
}
docker run --detach --name $Name --user root --publish "${Bind}:${Port}:8080" @StatsArguments `
    --volume /var/run/docker.sock:/var/run/docker.sock `
    --env "Docker__Image=$ServerImage" --env "Docker__PublicHost=$PublicHost" --env "Docker__BindAddress=$Bind" `
    --env "Docker__MaxServers=$MaxServers" --env "Docker__EmptyExitSeconds=$EmptyExitSeconds" $Name | Out-Null
$Failed = $LASTEXITCODE
if ($Stats) {
    $env:Stats__ConnectionString = $env:Steam__ApiKey = $env:Replays__ConnectionString = $env:Crashes__ConnectionString = $null
}
if ($Failed -ne 0) {
    throw "Starting the match service failed (exit code $Failed)."
}
Write-Host "Match service: http://${PublicHost}:$Port, starting $ServerImage"
