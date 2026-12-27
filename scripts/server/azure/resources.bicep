// What's in the resource group. Deployed through main.bicep, which describes the parameters. The service adds a container
// instance per match, sweepsnipe-<code>-ci, and deletes it afterwards.

param location string
param workload string
param serviceImage string
param serverImage string
param steamAppId int
param allowedHosts string
param maxServers int
param monthlyBudget int
param budgetStart string
@description('Who is deploying, and so may set the Steam key.')
param deployerId string

// For names that must be unique across Azure.
var suffix = uniqueString(resourceGroup().id)
var steamKeySecret = 'steam-api-key'
var testAppId = 480

func role(id string) string => subscriptionResourceId('Microsoft.Authorization/roleDefinitions', id)
var acrPull = role('7f951dda-4ed3-4680-a7ca-43fe172d538d')
var containerInstancesContributor = role('5d977122-f97e-4b4d-a52f-6b43003ddb4d')
var managedIdentityOperator = role('f1a07417-d97a-45cb-824c-7a7467783830')
var keyVaultSecretsUser = role('4633458b-17de-408a-b874-0445c86b69e6')
var keyVaultSecretsOfficer = role('b86a8fe4-44ce-4948-aee5-eccb2c155cd7')

resource registry 'Microsoft.ContainerRegistry/registries@2025-11-01' = {
  // Registry names can't have hyphens.
  name: '${workload}cr${suffix}'
  location: location
  sku: { name: 'Basic' }
  properties: { adminUserEnabled: false }
}

// ---------------------------------------------------------------------------------------------------------------------
// Identities

// Servers face players, and whatever runs in one can act as its identity. So it can only pull images.
resource serverIdentity 'Microsoft.ManagedIdentity/userAssignedIdentities@2024-11-30' = {
  name: '${workload}-server-id'
  location: location
}

resource serverMayPull 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(registry.id, serverIdentity.id, acrPull)
  scope: registry
  properties: {
    principalId: serverIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: acrPull
  }
}

resource serviceIdentity 'Microsoft.ManagedIdentity/userAssignedIdentities@2024-11-30' = {
  name: '${workload}-service-id'
  location: location
}

resource serviceMayPull 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(registry.id, serviceIdentity.id, acrPull)
  scope: registry
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: acrPull
  }
}

resource serviceMayRunServers 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(resourceGroup().id, serviceIdentity.id, containerInstancesContributor)
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: containerInstancesContributor
  }
}

// To give servers their identity.
resource serviceMayAssign 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(serverIdentity.id, serviceIdentity.id, managedIdentityOperator)
  scope: serverIdentity
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: managedIdentityOperator
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// The Steam Web API key. deploy.ps1 puts it in, so that it's in no template or deployment history.

resource vault 'Microsoft.KeyVault/vaults@2025-05-01' = {
  // At most 24 characters.
  name: take('${workload}-kv-${suffix}', 24)
  location: location
  properties: {
    tenantId: tenant().tenantId
    sku: { family: 'A', name: 'standard' }
    enableRbacAuthorization: true
    softDeleteRetentionInDays: 7
  }
}

resource deployerMaySetKey 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(vault.id, deployerId, keyVaultSecretsOfficer)
  scope: vault
  properties: {
    principalId: deployerId
    roleDefinitionId: keyVaultSecretsOfficer
  }
}

resource serviceMayReadKey 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(vault.id, serviceIdentity.id, keyVaultSecretsUser)
  scope: vault
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: keyVaultSecretsUser
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// The match service

resource logs 'Microsoft.OperationalInsights/workspaces@2025-07-01' = {
  name: '${workload}-log'
  location: location
  properties: {
    sku: { name: 'PerGB2018' }
    retentionInDays: 30
    // It's billed by the GB, and a flood of requests is a flood of logs.
    workspaceCapping: { dailyQuotaGb: 1 }
  }
}

resource environment 'Microsoft.App/managedEnvironments@2025-07-01' = {
  name: '${workload}-cae'
  location: location
  properties: {
    appLogsConfiguration: {
      destination: 'log-analytics'
      logAnalyticsConfiguration: {
        customerId: logs.properties.customerId
        sharedKey: logs.listKeys().primarySharedKey
      }
    }
  }
}

resource service 'Microsoft.App/containerApps@2025-07-01' = if (!empty(serviceImage)) {
  name: '${workload}-ca'
  location: location
  dependsOn: [serviceMayPull, serviceMayReadKey, serviceMayRunServers, serviceMayAssign, serverMayPull]
  identity: {
    type: 'UserAssigned'
    userAssignedIdentities: { '${serviceIdentity.id}': {} }
  }
  properties: {
    environmentId: environment.id
    configuration: {
      activeRevisionsMode: 'Single'
      ingress: {
        external: true
        targetPort: 8080
        transport: 'http'
        allowInsecure: false
      }
      registries: [
        { server: registry.properties.loginServer, identity: serviceIdentity.id }
      ]
      secrets: [
        {
          name: steamKeySecret
          keyVaultUrl: '${vault.properties.vaultUri}secrets/${steamKeySecret}'
          identity: serviceIdentity.id
        }
      ]
    }
    template: {
      // Always one, never two: it counts servers and starts in memory (AzureServerHost, StartLimiter).
      scale: { minReplicas: 1, maxReplicas: 1 }
      containers: [
        {
          name: 'service'
          image: '${registry.properties.loginServer}/${serviceImage}'
          resources: { cpu: json('0.25'), memory: '0.5Gi' }
          probes: [
            { type: 'Startup', httpGet: { path: '/health', port: 8080 }, periodSeconds: 2, failureThreshold: 30 }
            { type: 'Liveness', httpGet: { path: '/health', port: 8080 }, periodSeconds: 30 }
          ]
          env: [
            { name: 'ServerHost', value: 'Azure' }
            { name: 'Azure__SubscriptionId', value: subscription().subscriptionId }
            { name: 'Azure__ResourceGroup', value: resourceGroup().name }
            { name: 'Azure__Location', value: location }
            { name: 'Azure__Registry', value: registry.properties.loginServer }
            { name: 'Azure__Image', value: serverImage }
            { name: 'Azure__ServerIdentity', value: serverIdentity.id }
            { name: 'Azure__ServiceIdentityClientId', value: serviceIdentity.properties.clientId }
            { name: 'Azure__MaxServers', value: string(maxServers) }
            { name: 'Steam__ApiKey', secretRef: steamKeySecret }
            { name: 'Steam__AppId', value: string(steamAppId) }
            // A publisher's key, which goes with an app of our own, has its own address.
            { name: 'Steam__ApiUrl', value: steamAppId == testAppId ? 'https://api.steampowered.com' : 'https://partner.steam-api.com' }
            { name: 'Steam__AllowedHosts', value: allowedHosts }
          ]
        }
      ]
    }
  }
}

// ---------------------------------------------------------------------------------------------------------------------

resource budget 'Microsoft.Consumption/budgets@2024-08-01' = {
  name: '${workload}-budget'
  properties: {
    category: 'Cost'
    amount: monthlyBudget
    timeGrain: 'Monthly'
    timePeriod: { startDate: budgetStart }
    notifications: {
      Spent80: { enabled: true, operator: 'GreaterThan', threshold: 80, thresholdType: 'Actual', contactEmails: [], contactRoles: ['Owner'] }
      Forecast100: { enabled: true, operator: 'GreaterThan', threshold: 100, thresholdType: 'Forecasted', contactEmails: [], contactRoles: ['Owner'] }
    }
  }
}

output registryName string = registry.name
output loginServer string = registry.properties.loginServer
output vaultName string = vault.name
output serviceUrl string = empty(serviceImage) ? '' : 'https://${service!.properties.configuration.ingress.fqdn}'
