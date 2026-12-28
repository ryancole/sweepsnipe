<#
.SYNOPSIS
    Runs the match service in Docker on this machine: the game's "Host a duel" then starts servers here.

.DESCRIPTION
    Builds src\MatchService into an image and starts it as the container sweepsnipe-match-service, replacing one that's
    already running. Matches in progress aren't affected. Needs the .NET 11 SDK and a server image from build.ps1.
    Whoever can reach the service can start servers, up to -MaxServers.
    Its servers let anyone in, without checking who they are on Steam.

    See what it does:  docker logs -f sweepsnipe-match-service
    Stop it:           docker rm -f sweepsnipe-match-service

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
    [int] $EmptyExitSeconds = 120
)

$ErrorActionPreference = 'Stop'

$Name = 'sweepsnipe-match-service'
docker image inspect $ServerImage --format '{{.Id}}' | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "There's no image $ServerImage. Run scripts\server\build.ps1 first."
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
docker run --detach --name $Name --user root --publish "${Bind}:${Port}:8080" `
    --volume /var/run/docker.sock:/var/run/docker.sock `
    --env "Docker__Image=$ServerImage" --env "Docker__PublicHost=$PublicHost" --env "Docker__BindAddress=$Bind" `
    --env "Docker__MaxServers=$MaxServers" --env "Docker__EmptyExitSeconds=$EmptyExitSeconds" $Name | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "Starting the match service failed (exit code $LASTEXITCODE)."
}
Write-Host "Match service: http://${PublicHost}:$Port, starting $ServerImage"
