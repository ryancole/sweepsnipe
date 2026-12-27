// What's in the resource group: a private registry for the server's image, and a container with a public UDP port.
// Deployed through main.bicep, which describes the parameters.

param location string
param workload string
param image string
param map string
param bots int
param botDifficulty string
param cpu int
param memoryGb int

var port = 7777
// For names that must be unique across Azure.
var suffix = uniqueString(resourceGroup().id)
var acrPull = subscriptionResourceId('Microsoft.Authorization/roleDefinitions', '7f951dda-4ed3-4680-a7ca-43fe172d538d')

resource registry 'Microsoft.ContainerRegistry/registries@2025-11-01' = {
  // Registry names can't have hyphens.
  name: '${workload}cr${suffix}'
  location: location
  sku: { name: 'Basic' }
  properties: { adminUserEnabled: false }
}

resource identity 'Microsoft.ManagedIdentity/userAssignedIdentities@2024-11-30' = {
  name: '${workload}-id'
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

resource server 'Microsoft.ContainerInstance/containerGroups@2025-09-01' = if (!empty(image)) {
  name: '${workload}-ci'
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
      dnsNameLabel: '${workload}-${suffix}'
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
