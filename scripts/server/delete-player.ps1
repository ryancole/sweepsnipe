<#
.SYNOPSIS
    Deletes a player's data, given their Steam ID: from this machine's database and replays, or with -Azure from the real ones.

.DESCRIPTION
    Shows what there is, asks, and deletes: their rating, crash reports and clips, the replays of all their matches with everyone's clips of
    those, and their account in the results of those matches. The matches stay, so their opponents' stats don't change.
    See etc\design\player-stats.md. Needs the .NET 11 SDK.

    The match service is stopped meanwhile, for a minute or so, as it remembers what it has read for up to a day. Matches in
    progress go on, and their servers try again to send results. Nobody can host, join or search until it's back.

    If it fails, run it again: their account is cleared last, so it finds what's left. If they play again afterwards, there's
    new data. It refuses for 25 minutes after their last match, whose replay may still be on its way.

    With -Azure it works as whoever is signed in to az, who must be who last ran deploy.ps1, and uses the subscription
    "az account show" names. It lets this machine's address through the database's firewall for a moment.
    Azure's backups of the database keep what was deleted for 7 days.

.EXAMPLE
    .\scripts\server\delete-player.ps1 76561198000000001
    What run-service.ps1 -Stats recorded on this machine.

.EXAMPLE
    .\scripts\server\delete-player.ps1 76561198000000001 -Azure -WhatIf
    Shows what would be deleted on Azure, and deletes nothing.
#>
[CmdletBinding(DefaultParameterSetName = 'Local')]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidatePattern('^7656\d{13}$')]
    [string] $SteamId,

    [Parameter(Mandatory, ParameterSetName = 'Azure')]
    [switch] $Azure,

    # As for run-service.ps1.
    [Parameter(ParameterSetName = 'Local')]
    [string] $SqlServer = 'localhost',

    # Others than those of run-service.ps1, for trying this script.
    [Parameter(ParameterSetName = 'Local')]
    [string] $Database = 'SweepSnipe',

    [Parameter(ParameterSetName = 'Local')]
    [string] $StorageContainer = 'sweepsnipe-storage',

    [Parameter(ParameterSetName = 'Local')]
    [string] $ServiceContainer = 'sweepsnipe-match-service',

    [switch] $WhatIf
)

$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'azure\stats-sql.ps1')

$Project = Join-Path $PSScriptRoot '..\..\src\PlayerDeletion'
$Group = 'sweepsnipe-rg'
$App = 'sweepsnipe-ca'
$Nothing = 3
$TooSoon = 4

function Test-Container([string] $Name, [switch] $Running) {
    [bool] (docker ps ($Running ? @() : @('--all')) --quiet --filter "name=^$Name$")
}

function Set-AzureService([ValidateSet('start', 'stop')] [string] $Action, [string] $Id, [string] $Url) {
    Invoke-Checked "Asking the match service to $Action" { az rest --method post --url "https://management.azure.com$Id/${Action}?api-version=2025-01-01" --output none }
    $Wanted = $Action -eq 'stop' ? 'Stopped' : 'Running'
    $Deadline = (Get-Date).AddMinutes(5)
    while ($true) {
        $Status = az rest --method get --url "https://management.azure.com${Id}?api-version=2025-01-01" --query properties.runningStatus --output tsv
        $Answers = [bool] (Invoke-RestMethod "$Url/health" -TimeoutSec 10 -SkipHttpErrorCheck -StatusCodeVariable Code -ErrorAction SilentlyContinue) -and $Code -eq 200
        if ($Status -eq $Wanted -and $Answers -eq ($Action -eq 'start')) { return }
        if ((Get-Date) -gt $Deadline) { throw "The match service didn't $Action in time: it's $Status." }
        Start-Sleep -Seconds 5
    }
}

$StartService = $null
$Stopped = $false
$CleanUp = @()
try {
    if ($Azure) {
        $Sql = Invoke-Checked 'Finding the database' { az sql server list --resource-group $Group --query '[0].{name: name, address: fullyQualifiedDomainName}' --output json } | ConvertFrom-Json
        $Storage = Invoke-Checked 'Finding the storage' { az storage account list --resource-group $Group --query '[0].primaryEndpoints.blob' --output tsv }
        $Service = Invoke-Checked 'Finding the match service' { az containerapp show --resource-group $Group --name $App --query '{id: id, host: properties.configuration.ingress.fqdn, status: properties.runningStatus}' --output json } | ConvertFrom-Json
        if (-not $Sql -or -not $Storage) { throw "There's no database or no storage in $Group. Run deploy.ps1 first." }

        # Wakes the database up, and has the firewall let this machine in.
        $Rule = '--resource-group', $Group, '--server', $Sql.name, '--name', "delete-player-$([guid]::NewGuid())"
        $CleanUp += { az sql server firewall-rule delete @Rule --output none 2>$null }
        $Where = [pscustomobject] @{ sqlServerAddress = @{ value = $Sql.address }; databaseName = @{ value = 'sweepsnipe-sqldb' } }
        Invoke-StatsSql $Where 'SELECT 1' {
            param($Address)
            Invoke-Checked 'Opening the database to this machine' {
                az sql server firewall-rule create @Rule --start-ip-address $Address --end-ip-address $Address --output none
            }
        }
        $env:PLAYER_AZURE = '1'
        $env:PLAYER_SQL = "Server=$($Sql.address);Database=sweepsnipe-sqldb;Encrypt=true;Connect Timeout=30"
        $env:PLAYER_STORAGE = $Storage
        $StopService = { Set-AzureService stop $Service.id "https://$($Service.host)" }
        # One that was stopped before stays so.
        if ($Service.status -ne 'Stopped') { $StartService = { Set-AzureService start $Service.id "https://$($Service.host)" } }
    }
    else {
        if (-not (Test-Container $StorageContainer)) {
            throw "There's no container $StorageContainer, which has the replays. Start it with run-service.ps1 -Stats."
        }
        if (-not (Test-Container $StorageContainer -Running)) {
            Invoke-Checked 'Starting the storage' { docker start $StorageContainer | Out-Null }
            $CleanUp += { docker stop $StorageContainer | Out-Null }
        }
        # Its key is a new one each time run-service.ps1 makes it.
        $Accounts = Invoke-Checked 'Reading the storage''s key' { docker inspect $StorageContainer --format '{{range .Config.Env}}{{println .}}{{end}}' } | Where-Object { $_ -like 'AZURITE_ACCOUNTS=*' }
        $Name, $Key = ($Accounts -replace '^AZURITE_ACCOUNTS=', '') -split ':', 2
        $Port = (Invoke-Checked 'Finding the storage' { docker port $StorageContainer 10000 } | Select-Object -First 1) -replace '^.*:', ''
        $env:PLAYER_AZURE = $null
        $env:PLAYER_SQL = "Server=$SqlServer;Database=$Database;Integrated Security=true;TrustServerCertificate=true"
        $env:PLAYER_STORAGE = "DefaultEndpointsProtocol=http;AccountName=$Name;AccountKey=$Key;BlobEndpoint=http://127.0.0.1:$Port/$Name"
        $StopService = { Invoke-Checked 'Stopping the match service' { docker stop $ServiceContainer | Out-Null } }
        if (Test-Container $ServiceContainer -Running) { $StartService = { Invoke-Checked 'Starting the match service' { docker start $ServiceContainer | Out-Null } } }
    }

    Invoke-Checked 'Building the tool' { dotnet build $Project --nologo --verbosity quiet -consoleLoggerParameters:ErrorsOnly | Out-Host }
    $Tool = Join-Path $Project 'bin\Debug\net11.0\PlayerDeletion.dll'
    Write-Host "On $($Azure ? 'Azure' : "this machine ($Database)"):"
    dotnet $Tool show $SteamId | Out-Host
    if ($LASTEXITCODE -in $Nothing, $TooSoon) { return }
    if ($LASTEXITCODE -ne 0) { throw "Looking for what there is of $SteamId failed." }
    if ($WhatIf) { return }

    Write-Host "This can't be undone.$($StartService ? ' The match service stops meanwhile.' : '')"
    if ((Read-Host 'To delete it, type the Steam ID again') -ne $SteamId) {
        Write-Host 'Nothing was deleted.'
        return
    }
    if ($StartService) {
        $Stopped = $true
        & $StopService
    }
    dotnet $Tool delete $SteamId | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Deleting failed, perhaps halfway. Run this again: it goes on from there." }
}
finally {
    $env:PLAYER_AZURE = $env:PLAYER_SQL = $env:PLAYER_STORAGE = $null
    foreach ($Do in $CleanUp) { & $Do }
    if ($Stopped) { & $StartService }
}
