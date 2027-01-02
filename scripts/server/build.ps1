<#
.SYNOPSIS
    Builds the dedicated server as a Linux container image, sweepsnipe-server:<commit>, also tagged latest.

.DESCRIPTION
    Also keeps its symbols in Symbols\<commit>, for reading its crash reports: see etc\design\crash-reports.md. Needs the
    .NET 11 SDK for that.

    Compiles, cooks and packages inside Epic's engine image, so it needs only Docker, not a source-built engine. That
    image is private: link your GitHub account to your Epic one, then sign in once with "docker login ghcr.io", using a
    GitHub token (classic) with the read:packages scope as the password.

.EXAMPLE
    .\scripts\server\build.ps1
    A Shipping server.

.EXAMPLE
    .\scripts\server\build.ps1 -Configuration Development -Run
    One with logs, started on this machine at 127.0.0.1:7777. Never host it publicly: in Development builds the engine
    runs console commands that clients send.
#>
[CmdletBinding()]
param(
    [ValidateSet('Shipping', 'Development')]
    [string] $Configuration = 'Shipping',

    # The engine image to build in. Its version must match the game clients'.
    [string] $EngineImage = 'ghcr.io/epicgames/unreal-engine:dev-slim-5.9.0',

    # Run the server here once it's built. Ctrl+C stops it.
    [switch] $Run
)

$ErrorActionPreference = 'Stop'

& (Join-Path $PSScriptRoot '..\restore-epic-content.ps1') -Check

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Tag = git -C $Root rev-parse --short HEAD
if ($LASTEXITCODE -ne 0) { throw "Git can't read $Root." }
if (git -C $Root status --porcelain) {
    $Tag += '-modified'
}
if ($Configuration -ne 'Shipping') {
    $Tag += "-$($Configuration.ToLower())"
}
$Image = "sweepsnipe-server:$Tag"

$Source = & (Join-Path $PSScriptRoot '..\get-source-id.ps1')
$BuildArguments = '--file', (Join-Path $PSScriptRoot 'Dockerfile'), '--build-arg', "ENGINE_IMAGE=$EngineImage", '--build-arg', "CONFIGURATION=$Configuration"
# First its symbols, as the image names them. Both builds share the stage that compiles, so the second only copies.
$Exported = Join-Path ([IO.Path]::GetTempPath()) "sweepsnipe-server-symbols-$PID"
try {
    docker build @BuildArguments --target symbols --output "type=local,dest=$Exported" $Root
    if ($LASTEXITCODE -ne 0) { throw "Building the server failed (exit code $LASTEXITCODE)." }
    # Unless something changed meanwhile: then it would compile again, and be another server than the symbols are of.
    if ((& (Join-Path $PSScriptRoot '..\get-source-id.ps1')) -ne $Source) {
        throw "src\SweepSnipe changed while the server was being built. Run this again."
    }
    $SymbolFile = Get-ChildItem $Exported -Filter '*.sym' | Select-Object -First 1
    if (-not $SymbolFile) { throw "The build left no symbols." }
    $BuildId = dotnet run --project (Join-Path $Root 'src\CrashReader') --verbosity quiet -- keep-server (Join-Path $Root 'Symbols') $SymbolFile.FullName $Tag $Configuration
    if ($LASTEXITCODE -ne 0) { throw "Keeping the server's symbols failed. Without them, its crash reports can't be read." }
}
finally {
    Remove-Item $Exported -Recurse -Force -ErrorAction SilentlyContinue
}
$BuildId = $BuildId | Select-Object -Last 1
docker build @BuildArguments --build-arg "BUILD_ID=$BuildId" --tag $Image --tag sweepsnipe-server:latest --label "sweepsnipe.source=$Source" $Root
if ($LASTEXITCODE -ne 0) {
    throw "Building the server failed (exit code $LASTEXITCODE)."
}
Write-Host "Built $Image, from source $Source. Its symbols: Symbols\$Tag\$BuildId"

if ($Run) {
    # Without the match service nobody can have a pass, so it takes anyone.
    docker run --rm --init --interactive --tty --publish 7777:7777/udp --env SWEEPSNIPE_ALLOW_ANYONE=1 $Image
}
