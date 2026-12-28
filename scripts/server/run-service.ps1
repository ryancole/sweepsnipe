<#
.SYNOPSIS
    Runs the match service in Docker on this machine: the game's "Host a duel" then starts servers here.

.DESCRIPTION
    Builds src\MatchService into an image and starts it as the container sweepsnipe-match-service, replacing one that's
    already running. Matches in progress aren't affected. Needs the .NET 11 SDK and a server image from build.ps1.
    Whoever can reach the service can start servers, up to -MaxServers.
    Its servers let anyone in, without checking who they are on Steam, unless you use -Stats.

    With -Stats it records matches in a SQL Server of its own, the container sweepsnipe-sql, which keeps them until you
    delete it. That needs a Steam Web API key, as stats belong to Steam accounts: https://steamcommunity.com/dev/apikey.
    It asks for one, or takes it from the environment variable STEAM_WEB_API_KEY. Hosting and joining then need Steam.

    See what it does:  docker logs -f sweepsnipe-match-service
    Stop it:           docker rm -f sweepsnipe-match-service
    Forget all stats:  docker rm -f -v sweepsnipe-sql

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
    [switch] $Stats
)

$ErrorActionPreference = 'Stop'

$Name = 'sweepsnipe-match-service'
docker image inspect $ServerImage --format '{{.Id}}' | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "There's no image $ServerImage. Run scripts\server\build.ps1 first."
}

$SqlName = 'sweepsnipe-sql'
$Network = 'sweepsnipe'
$StatsArguments = @()
if ($Stats) {
    $SteamKey = $env:STEAM_WEB_API_KEY ? $env:STEAM_WEB_API_KEY : (Read-Host -MaskInput 'Steam Web API key')
    if ($SteamKey -notmatch '^[0-9A-Fa-f]{32}$') { throw "That isn't a Steam Web API key: it has 32 hexadecimal digits." }

    if (-not (docker network ls --quiet --filter "name=^$Network$")) {
        docker network create $Network | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Creating the network $Network failed (exit code $LASTEXITCODE)." }
    }
    if (docker ps --all --quiet --filter "name=^$SqlName$") {
        docker start $SqlName | Out-Null
    }
    else {
        # Only containers on the network reach it: it has no port on this machine. Its password stays in its settings.
        $env:MSSQL_SA_PASSWORD = "Aa1-$([guid]::NewGuid())"
        try {
            docker run --detach --name $SqlName --network $Network --env ACCEPT_EULA=Y --env MSSQL_SA_PASSWORD mcr.microsoft.com/mssql/server:2022-latest | Out-Null
        }
        finally {
            $env:MSSQL_SA_PASSWORD = $null
        }
    }
    if ($LASTEXITCODE -ne 0) { throw "Starting the database failed (exit code $LASTEXITCODE)." }

    function Invoke-Sql([string] $Database, [string] $Sql) {
        # The script comes in on its input, and the container knows its password.
        $Sql | docker exec --interactive $SqlName bash -c "/opt/mssql-tools18/bin/sqlcmd -S localhost -U sa -P `"`$MSSQL_SA_PASSWORD`" -C -I -b -d $Database -i /dev/stdin" 2>&1
    }
    Write-Host 'Waiting for the database...'
    $Deadline = (Get-Date).AddMinutes(2)
    while ($true) {
        $Output = Invoke-Sql master "IF DB_ID('SweepSnipe') IS NULL CREATE DATABASE SweepSnipe;"
        if ($LASTEXITCODE -eq 0) { break }
        if ((Get-Date) -gt $Deadline) { throw "The database isn't answering: $Output" }
        Start-Sleep -Seconds 2
    }
    foreach ($Script in Get-ChildItem (Join-Path $PSScriptRoot 'sql') -Filter *.sql | Sort-Object Name) {
        $Output = Invoke-Sql SweepSnipe (Get-Content $Script -Raw)
        if ($LASTEXITCODE -ne 0) { throw "$($Script.Name) failed: $Output" }
    }
    $Password = docker exec $SqlName printenv MSSQL_SA_PASSWORD
    $StatsArguments = '--network', $Network, '--env', 'Stats__ConnectionString', '--env', 'Steam__ApiKey', '--env', 'Steam__ApiUrl=https://api.steampowered.com',
        '--env', "Docker__ServiceUrl=http://host.docker.internal:$Port"
}

dotnet publish (Join-Path $PSScriptRoot '..\..\src\MatchService') --nologo --verbosity quiet --os linux --arch x64 /t:PublishContainer
if ($LASTEXITCODE -ne 0) {
    throw "Building the match service failed (exit code $LASTEXITCODE)."
}

if (docker ps --all --quiet --filter "name=^$Name$") {
    docker rm --force $Name | Out-Null
}
$Bind = if ($PublicHost -in '127.0.0.1', 'localhost') { '127.0.0.1' } else { '0.0.0.0' }
# Root in its container, to use Docker's socket. That amounts to full control of Docker, so keep the service private.
if ($Stats) {
    # Through the environment, as other programs can see a command line.
    $env:Stats__ConnectionString = "Server=$SqlName;Database=SweepSnipe;User Id=sa;Password=$Password;TrustServerCertificate=true"
    $env:Steam__ApiKey = $SteamKey
}
docker run --detach --name $Name --user root --publish "${Bind}:${Port}:8080" @StatsArguments `
    --volume /var/run/docker.sock:/var/run/docker.sock `
    --env "Docker__Image=$ServerImage" --env "Docker__PublicHost=$PublicHost" --env "Docker__BindAddress=$Bind" `
    --env "Docker__MaxServers=$MaxServers" --env "Docker__EmptyExitSeconds=$EmptyExitSeconds" $Name | Out-Null
$Failed = $LASTEXITCODE
if ($Stats) {
    $env:Stats__ConnectionString = $env:Steam__ApiKey = $null
}
if ($Failed -ne 0) {
    throw "Starting the match service failed (exit code $Failed)."
}
Write-Host "Match service: http://${PublicHost}:$Port, starting $ServerImage"
