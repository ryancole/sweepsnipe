// Everything the dedicated server needs on Azure, starting with its resource group. Deployed by scripts/server/deploy.ps1,
// first without an image (the registry must exist to push to), then with one.
//
// Names are <workload>-<type>, with the type abbreviations from
// https://learn.microsoft.com/azure/cloud-adoption-framework/ready/azure-best-practices/resource-abbreviations

targetScope = 'subscription'

param location string = deployment().location

param workload string = 'sweepsnipe'

@description('Image to run, as repository:tag in the registry. Empty: everything but the container.')
param image string = ''

param map string = '/Game/Maps/Drydock'

@description('Bots to keep in the match, as far as there is room.')
@minValue(0)
param bots int = 0

@allowed(['Easy', 'Normal', 'Hard'])
param botDifficulty string = 'Normal'

param cpu int = 1
param memoryGb int = 2

resource group 'Microsoft.Resources/resourceGroups@2025-04-01' = {
  name: '${workload}-rg'
  location: location
}

module server 'server.bicep' = {
  scope: group
  params: {
    location: location
    workload: workload
    image: image
    map: map
    bots: bots
    botDifficulty: botDifficulty
    cpu: cpu
    memoryGb: memoryGb
  }
}

output resourceGroupName string = group.name
output registryName string = server.outputs.registryName
output loginServer string = server.outputs.loginServer
output address string = server.outputs.address
