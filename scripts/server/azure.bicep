// Hosting for the dedicated server: a private registry for its image and a container with a public UDP port.
// Deployed by scripts/server/deploy.ps1, first without an image (the registry must exist to push to), then with one.

param location string = resourceGroup().location

@description('Image to run, as repository:tag in the registry. Empty: only the registry.')
param image string = ''

param map string = '/Game/Maps/Drydock'

@description('Bots to keep in the match, as far as there is room.')
@minValue(0)
param bots int = 0

@allowed(['Easy', 'Normal', 'Hard'])
param botDifficulty string = 'Normal'

param cpu int = 1
param memoryGb int = 2

var port = 7777
var suffix = uniqueString(resourceGroup().id)
var acrPull = subscriptionResourceId('Microsoft.Authorization/roleDefinitions', '7f951dda-4ed3-4680-a7ca-43fe172d538d')

resource registry 'Microsoft.ContainerRegistry/registries@2023-07-01' = {
  name: 'sweepsnipe${suffix}'
  location: location
  sku: { name: 'Basic' }
  properties: { adminUserEnabled: false }
}

resource identity 'Microsoft.ManagedIdentity/userAssignedIdentities@2023-01-31' = {
  name: 'sweepsnipe-server'
  location: location
}

resource mayPull 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(registry.id, identity.id, acrPull)
  scope: registry
  properties: {
    principalId: identity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: acrPull
  }
}

resource server 'Microsoft.ContainerInstance/containerGroups@2023-05-01' = if (!empty(image)) {
  name: 'sweepsnipe-server'
  location: location
  dependsOn: [mayPull]
  identity: {
    type: 'UserAssigned'
    userAssignedIdentities: { '${identity.id}': {} }
  }
  properties: {
    osType: 'Linux'
    restartPolicy: 'Always'
    imageRegistryCredentials: [
      { server: registry.properties.loginServer, identity: identity.id }
    ]
    // The address can change when the container restarts; the name doesn't.
    ipAddress: {
      type: 'Public'
      dnsNameLabel: 'sweepsnipe-${suffix}'
      ports: [{ port: port, protocol: 'UDP' }]
    }
    containers: [
      {
        name: 'server'
        properties: {
          image: '${registry.properties.loginServer}/${image}'
          ports: [{ port: port, protocol: 'UDP' }]
          resources: { requests: { cpu: cpu, memoryInGB: memoryGb } }
          environmentVariables: [
            { name: 'MAP', value: map }
            { name: 'BOTS', value: string(bots) }
            { name: 'BOT_DIFFICULTY', value: botDifficulty }
            { name: 'PORT', value: string(port) }
          ]
        }
      }
    ]
  }
}

output registryName string = registry.name
output loginServer string = registry.properties.loginServer
output address string = empty(image) ? '' : '${server!.properties.ipAddress.fqdn}:${port}'
