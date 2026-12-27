<#
.SYNOPSIS
    Puts the match service on Azure, with a server image built by build.ps1, and prints the service's address.

.DESCRIPTION
    Creates or updates the resource group sweepsnipe-rg from azure\main.bicep; what's in it is described in
    etc\design\azure-matches.md. Uses the subscription "az account show" names, and needs the Owner role on it (or
    Contributor and User Access Administrator), as it says who may do what. Needs Docker and the .NET 11 SDK.

    The first time, it asks for the Steam Web API key and puts it in the key vault. Matches in progress survive an update.

    It costs about $11 a month, and about $0.05 an hour for each server while it runs. To stop players starting servers:
        az containerapp ingress disable --resource-group sweepsnipe-rg --name sweepsnipe-ca
    Deleting the resource group removes everything. Do that first to move to another region. The key vault's name stays
    taken for 7 days, unless you also run: az keyvault purge --name <vault>

.EXAMPLE
    .\scripts\server\deploy.ps1 -Tag 856b71d -Location westus2 -AllowedHosts 76561198000000001,76561198000000002

.EXAMPLE
    .\scripts\server\deploy.ps1 -Tag 856b71d -Location westus2 -AllowedHosts 76561198000000001 -WhatIf
    Shows what would change on Azure, and changes nothing.
#>
[CmdletBinding()]
param(
    # The server's tag, as build.ps1 printed it. Players' games must be built from the same commit.
    [Parameter(Mandatory)]
    [string] $Tag,

    # Azure region. Choose one close to the players.
    [Parameter(Mandatory)]
    [string] $Location,

    # Steam IDs (17 digits) of who may start matches. Anyone can join them.
    [ValidatePattern('^\d{17}$')]
    [string[]] $AllowedHosts = @(),

    # The game's own app id, once it has one. Then everyone who has the game may start matches, without -AllowedHosts.
    [int] $SteamAppId = 480,

    # Servers that may run at once. This is what limits the cost.
    [ValidateRange(1, 50)]
    [int] $MaxServers = 4,

    # Azure emails the subscription's owners when a month's spending nears this.
    [int] $MonthlyBudget = 50,

    # Ask for the Steam key again, to replace it.
    [switch] $NewSteamKey,

    [switch] $WhatIf
)

$ErrorActionPreference = 'Stop'

if ($Tag -like '*-development') {
    throw "Development servers run console commands that clients send. Build a Shipping one."
}
if ($SteamAppId -eq 480 -and -not $AllowedHosts) {
    throw "Anyone on Steam can get a ticket for Valve's test app. Say who may start matches with -AllowedHosts."
}

function Invoke-Checked([string] $What, [scriptblock] $Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$What failed (exit code $LASTEXITCODE)."
    }
}

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$ServiceTag = git -C $Root rev-parse --short HEAD
if (git -C $Root status --porcelain -- src/MatchService) {
    $ServiceTag += '-modified'
}
$ServerImage = "sweepsnipe-server:$Tag"
$ServiceImage = "sweepsnipe-match-service:$ServiceTag"
$SecretName = 'steam-api-key'

# A budget's start can't change, so an existing one keeps it.
$BudgetStart = az consumption budget show --resource-group sweepsnipe-rg --budget-name sweepsnipe-budget `
    --query timePeriod.startDate --output tsv 2>$null
$BudgetStart = if ($LASTEXITCODE -eq 0 -and $BudgetStart) { $BudgetStart.Substring(0, 10) } else { (Get-Date).ToUniversalTime().ToString('yyyy-MM-01') }

$Template = @(
    '--location', $Location, '--name', "sweepsnipe-$Location", '--template-file', (Join-Path $PSScriptRoot 'azure\main.bicep')
    '--parameters', "location=$Location", "steamAppId=$SteamAppId", "allowedHosts=$($AllowedHosts -join ',')"
    "maxServers=$MaxServers", "monthlyBudget=$MonthlyBudget", "budgetStart=$BudgetStart"
)
$Images = "serviceImage=$ServiceImage", "serverImage=$ServerImage"

if ($WhatIf) {
    Invoke-Checked 'Preview' { az deployment sub what-if @Template @Images }
    return
}

function Deploy-Template([string[]] $Parameters) {
    $Json = Invoke-Checked 'Deployment' { az deployment sub create @Template @Parameters --query properties.outputs --output json }
    $Json | ConvertFrom-Json
}

function Push-Image([string] $Image, [string] $LoginServer) {
    Invoke-Checked "Tagging $Image" { docker tag $Image "$LoginServer/$Image" }
    Invoke-Checked "Pushing $Image" { docker push "$LoginServer/$Image" }
}

function Set-SteamKey([string] $Vault) {
    # The right to do this comes with the deployment, and can take minutes to work.
    $Deadline = (Get-Date).AddMinutes(5)
    while ($true) {
        $Found = az keyvault secret list --vault-name $Vault --query "[?name=='$SecretName'].name" --output tsv 2>$null
        if ($LASTEXITCODE -eq 0) { break }
        if ((Get-Date) -gt $Deadline) { throw "Can't read the key vault $Vault." }
        Write-Host 'Waiting for access to the key vault...'
        Start-Sleep -Seconds 10
    }
    if ($Found -and -not $NewSteamKey) { return }
    $Key = Read-Host -MaskInput 'Steam Web API key'
    if ($Key -notmatch '^[0-9A-Fa-f]{32}$') { throw "That isn't a Steam Web API key: it has 32 hexadecimal digits." }
    # Through a file, as other programs can see a command line.
    $File = New-TemporaryFile
    try {
        Set-Content -Path $File -Value $Key -NoNewline
        Invoke-Checked 'Storing the Steam key' { az keyvault secret set --vault-name $Vault --name $SecretName --file $File --encoding utf-8 --output none }
    }
    finally {
        Remove-Item $File
    }
}

Invoke-Checked "Finding $ServerImage" { docker image inspect $ServerImage --format 'Found {{.Id}}' }
Invoke-Checked 'Building the match service' {
    dotnet publish (Join-Path $Root 'src\MatchService') --nologo --verbosity quiet --os linux --arch x64 /t:PublishContainer "-p:ContainerImageTag=$ServiceTag"
}

# A subscription that hasn't used these services before has to turn them on. Takes no time if it has.
foreach ($Provider in 'App', 'Consumption', 'ContainerInstance', 'ContainerRegistry', 'KeyVault', 'ManagedIdentity', 'OperationalInsights') {
    Invoke-Checked "Registering Microsoft.$Provider" { az provider register --namespace "Microsoft.$Provider" --wait }
}
$Base = Deploy-Template @()
Set-SteamKey $Base.vaultName.value

Invoke-Checked 'Signing in to the registry' { az acr login --name $Base.registryName.value }
Push-Image $ServerImage $Base.loginServer.value
Push-Image $ServiceImage $Base.loginServer.value

$Url = (Deploy-Template $Images).serviceUrl.value
Invoke-RestMethod "$Url/health" -MaximumRetryCount 12 -RetryIntervalSec 5 | Out-Null
Write-Host "The match service is up: $Url"
Write-Host "Try it: .\scripts\launch.ps1 -Menu -MatchService $Url"
