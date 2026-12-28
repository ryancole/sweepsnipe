// Everything hosting needs on Azure, starting with its resource group: the match service, and what it starts servers with.
// Deployed by scripts/server/deploy.ps1, first without images (the registry must exist to push to, and the key vault to
// put the Steam key in, and the database before the service uses it), then with them. Design: etc/design/azure-matches.md.
//
// Names are <workload>-<type>, with the type abbreviations from
// https://learn.microsoft.com/azure/cloud-adoption-framework/ready/azure-best-practices/resource-abbreviations

targetScope = 'subscription'

param location string = deployment().location

param workload string = 'sweepsnipe'

@description('Image of the match service, as repository:tag in the registry. Empty: everything but the service.')
param serviceImage string = ''

@description('Image of the servers it starts, as repository:tag in the registry.')
param serverImage string = ''

@description('The game\'s Steam app id, which deploy.ps1 takes from DefaultEngine.ini. 480 is Valve\'s test app, which anyone can get tickets for.')
param steamAppId int

@description('Steam IDs that may start matches, separated by commas. Empty: anyone with a Steam ticket for the app, which for 480 is anyone on Steam.')
param allowedHosts string = ''

@description('Servers that may run at once. This is what limits the cost.')
@minValue(1)
@maxValue(50)
param maxServers int = 4

@description('Azure emails the subscription\'s owners when a month\'s spending nears this, in the billing currency. It doesn\'t stop anything.')
@minValue(1)
param monthlyBudget int = 50

@description('First day of the month the budget began. It can\'t change once the budget exists.')
param budgetStart string = utcNow('yyyy-MM-01')

resource group 'Microsoft.Resources/resourceGroups@2025-04-01' = {
  name: '${workload}-rg'
  location: location
}

module resources 'resources.bicep' = {
  scope: group
  params: {
    location: location
    workload: workload
    serviceImage: serviceImage
    serverImage: serverImage
    steamAppId: steamAppId
    allowedHosts: allowedHosts
    maxServers: maxServers
    monthlyBudget: monthlyBudget
    budgetStart: budgetStart
    deployerId: deployer().objectId
  }
}

output resourceGroupName string = group.name
output registryName string = resources.outputs.registryName
output loginServer string = resources.outputs.loginServer
output vaultName string = resources.outputs.vaultName
output sqlServerName string = resources.outputs.sqlServerName
output sqlServerAddress string = resources.outputs.sqlServerAddress
output databaseName string = resources.outputs.databaseName
output serviceIdentityName string = resources.outputs.serviceIdentityName
output serviceIdentityClientId string = resources.outputs.serviceIdentityClientId
output serviceUrl string = resources.outputs.serviceUrl
