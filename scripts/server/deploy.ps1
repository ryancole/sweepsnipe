<#
.SYNOPSIS
    Puts a server image built by build.ps1 on Azure and prints the address players join.

.DESCRIPTION
    Creates or updates the resource group sweepsnipe-rg, with a private container registry and one Azure Container
    Instance, from azure\main.bicep. Uses the subscription "az account show" names, and needs the Owner role on it (or
    Contributor and User Access Administrator), as it lets the container pull from the registry. The container is billed
    while it runs, the registry always:
        az container stop  --resource-group sweepsnipe-rg --name sweepsnipe-ci
        az container start --resource-group sweepsnipe-rg --name sweepsnipe-ci
    Deleting the resource group removes everything. Do that first to move to another region.

.EXAMPLE
    .\scripts\server\deploy.ps1 -Tag 856b71d -Location westus2

.EXAMPLE
    .\scripts\server\deploy.ps1 -Tag 856b71d -Location westus2 -Map /Game/Maps/Farfield -Bots 1
#>
[CmdletBinding()]
param(
    # The tag build.ps1 printed.
    [Parameter(Mandatory)]
    [string] $Tag,

    # Azure region. Choose one close to the players.
    [Parameter(Mandatory)]
    [string] $Location,

    [string] $Map = '/Game/Maps/Drydock',

    [ValidateRange(0, 32)]
    [int] $Bots = 0,

    [ValidateSet('Easy', 'Normal', 'Hard')]
    [string] $BotDifficulty = 'Normal'
)

$ErrorActionPreference = 'Stop'

if ($Tag -like '*-development') {
    throw "Development servers run console commands that clients send. Build a Shipping one."
}

function Invoke-Checked([string] $What, [scriptblock] $Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$What failed (exit code $LASTEXITCODE)."
    }
}

$Image = "sweepsnipe-server:$Tag"
Invoke-Checked "Finding $Image" { docker image inspect $Image --format 'Found {{.Id}}' }

function Deploy-Template([string[]] $Parameters) {
    $Json = Invoke-Checked 'Deployment' {
        az deployment sub create --location $Location --name "sweepsnipe-$Location" `
            --template-file (Join-Path $PSScriptRoot 'azure\main.bicep') --query properties.outputs --output json `
            --parameters "location=$Location" @Parameters
    }
    $Json | ConvertFrom-Json
}

# A subscription that hasn't used these services before has to turn them on. Takes no time if it has.
foreach ($Provider in 'Microsoft.ContainerRegistry', 'Microsoft.ContainerInstance', 'Microsoft.ManagedIdentity') {
    Invoke-Checked "Registering $Provider" { az provider register --namespace $Provider --wait }
}
$Registry = Deploy-Template @()

$Remote = "$($Registry.loginServer.value)/$Image"
Invoke-Checked 'Signing in to the registry' { az acr login --name $Registry.registryName.value }
Invoke-Checked 'Tagging the image' { docker tag $Image $Remote }
Invoke-Checked 'Pushing the image' { docker push $Remote }

$Server = Deploy-Template @("image=$Image", "map=$Map", "bots=$Bots", "botDifficulty=$BotDifficulty")
Write-Host "Server is up. Join: $($Server.address.value)"
