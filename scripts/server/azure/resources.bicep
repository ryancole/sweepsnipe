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
@description('Who is deploying, and so may set the Steam key and delete replays.')
param deployerId string

// For names that must be unique across Azure.
var suffix = uniqueString(resourceGroup().id)
var steamKeySecret = 'steam-api-key'
var serviceName = '${workload}-ca'

func role(id string) string => subscriptionResourceId('Microsoft.Authorization/roleDefinitions', id)
var acrPull = role('7f951dda-4ed3-4680-a7ca-43fe172d538d')
var containerInstancesContributor = role('5d977122-f97e-4b4d-a52f-6b43003ddb4d')
var managedIdentityOperator = role('f1a07417-d97a-45cb-824c-7a7467783830')
var keyVaultSecretsUser = role('4633458b-17de-408a-b874-0445c86b69e6')
var keyVaultSecretsOfficer = role('b86a8fe4-44ce-4948-aee5-eccb2c155cd7')
var storageBlobDataContributor = role('ba92f5b4-2d11-453d-a403-e96b0029c9fe')
var storageBlobDelegator = role('db58b8e5-c6ad-4a2a-8342-4190687cbf4a')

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
// The players' stats: etc/design/player-stats.md. deploy.ps1 makes the tables and lets the service in, as that takes SQL.

resource sqlServer 'Microsoft.Sql/servers@2023-08-01' = {
  name: '${workload}-sql-${suffix}'
  location: location
  properties: {
    minimalTlsVersion: '1.2'
    publicNetworkAccess: 'Enabled'
    // No passwords. The administrator is whoever deploys; the name is only a label.
    administrators: {
      administratorType: 'ActiveDirectory'
      azureADOnlyAuthentication: true
      login: '${workload}-deployer'
      principalType: 'User'
      sid: deployerId
      tenantId: tenant().tenantId
    }
  }
}

// These addresses mean all of Azure, other customers included: the service has no address of its own. They still have to
// sign in as someone we let in.
resource azureMayConnect 'Microsoft.Sql/servers/firewallRules@2023-08-01' = {
  parent: sqlServer
  name: 'AllowAllWindowsAzureIps'
  properties: { startIpAddress: '0.0.0.0', endIpAddress: '0.0.0.0' }
}

resource statsDatabase 'Microsoft.Sql/servers/databases@2023-08-01' = {
  parent: sqlServer
  name: '${workload}-sqldb'
  location: location
  sku: { name: 'GP_S_Gen5', tier: 'GeneralPurpose', family: 'Gen5', capacity: 1 }
  properties: {
    // The free offer. Once a month's free amount is used up, it stops until the next, rather than cost anything. How long
    // it stays awake without use can't be set: giving any time but the default is an error.
    useFreeLimit: true
    freeLimitExhaustionBehavior: 'AutoPause'
    maxSizeBytes: 34359738368
    requestedBackupStorageRedundancy: 'Local'
    zoneRedundant: false
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Replays of matches: etc/design/replays.md. Servers and games reach a file only with a link from the service.

resource storage 'Microsoft.Storage/storageAccounts@2025-01-01' = {
  // At most 24 characters, without hyphens.
  name: take('${workload}st${suffix}', 24)
  location: location
  kind: 'StorageV2'
  sku: { name: 'Standard_LRS' }
  properties: {
    accessTier: 'Hot'
    minimumTlsVersion: 'TLS1_2'
    supportsHttpsTrafficOnly: true
    allowBlobPublicAccess: false
    // No keys to look after: the service signs in as its identity.
    allowSharedKeyAccess: false
  }
}

resource blobs 'Microsoft.Storage/storageAccounts/blobServices@2025-01-01' = {
  parent: storage
  name: 'default'
  properties: {
    // A player's data must be gone when it's deleted.
    deleteRetentionPolicy: { enabled: false }
  }
}

resource replays 'Microsoft.Storage/storageAccounts/blobServices/containers@2025-01-01' = {
  parent: blobs
  name: 'replays'
  properties: { publicAccess: 'None' }
}

// Crash reports of players' games: etc/design/crash-reports.md. Only the service writes them, and only whoever deploys reads them.
resource crashes 'Microsoft.Storage/storageAccounts/blobServices/containers@2025-01-01' = {
  parent: blobs
  name: 'crashes'
  properties: { publicAccess: 'None' }
}

resource replaysExpire 'Microsoft.Storage/storageAccounts/managementPolicies@2025-01-01' = {
  parent: storage
  name: 'default'
  properties: {
    policy: {
      rules: [
        {
          name: 'delete-old-replays'
          type: 'Lifecycle'
          enabled: true
          definition: {
            filters: { blobTypes: ['blockBlob'], prefixMatch: ['${replays.name}/recent/'] }
            // As the service has it: Replays.Kept.
            actions: { baseBlob: { delete: { daysAfterModificationGreaterThan: 30 } } }
          }
        }
        {
          name: 'delete-old-crash-reports'
          type: 'Lifecycle'
          enabled: true
          definition: {
            filters: { blobTypes: ['blockBlob'], prefixMatch: ['${crashes.name}/'] }
            // As the service has it: Crashes.Kept. The crash client's window promises it.
            actions: { baseBlob: { delete: { daysAfterModificationGreaterThan: 30 } } }
          }
        }
      ]
    }
  }
}

resource serviceMayUseReplays 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(replays.id, serviceIdentity.id, storageBlobDataContributor)
  scope: replays
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: storageBlobDataContributor
  }
}

// Being the owner isn't enough to read or delete files. For delete-player.ps1.
resource deployerMayDeleteReplays 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(replays.id, deployerId, storageBlobDataContributor)
  scope: replays
  properties: {
    principalId: deployerId
    roleDefinitionId: storageBlobDataContributor
  }
}

resource serviceMayStoreCrashes 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(crashes.id, serviceIdentity.id, storageBlobDataContributor)
  scope: crashes
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: storageBlobDataContributor
  }
}

// For read-crash.ps1 and delete-player.ps1.
resource deployerMayUseCrashes 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(crashes.id, deployerId, storageBlobDataContributor)
  scope: crashes
  properties: {
    principalId: deployerId
    roleDefinitionId: storageBlobDataContributor
  }
}

// To sign links with.
resource serviceMayMakeLinks 'Microsoft.Authorization/roleAssignments@2022-04-01' = {
  name: guid(storage.id, serviceIdentity.id, storageBlobDelegator)
  scope: storage
  properties: {
    principalId: serviceIdentity.properties.principalId
    principalType: 'ServicePrincipal'
    roleDefinitionId: storageBlobDelegator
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
  name: serviceName
  location: location
  dependsOn: [serviceMayPull, serviceMayReadKey, serviceMayRunServers, serviceMayAssign, serverMayPull, serviceMayUseReplays, serviceMayMakeLinks, serviceMayStoreCrashes]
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
            { name: 'Azure__ServiceUrl', value: 'https://${serviceName}.${environment.properties.defaultDomain}' }
            // Not a secret: it signs in as its identity.
            { name: 'Stats__ConnectionString', value: 'Server=${sqlServer.properties.fullyQualifiedDomainName};Database=${statsDatabase.name};Authentication=Active Directory Managed Identity;User Id=${serviceIdentity.properties.clientId};Connect Timeout=30' }
            { name: 'Replays__AccountUrl', value: storage.properties.primaryEndpoints.blob }
            { name: 'Crashes__AccountUrl', value: storage.properties.primaryEndpoints.blob }
            { name: 'Steam__ApiKey', secretRef: steamKeySecret }
            { name: 'Steam__AppId', value: string(steamAppId) }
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
output sqlServerName string = sqlServer.name
output sqlServerAddress string = sqlServer.properties.fullyQualifiedDomainName
output databaseName string = statsDatabase.name
output serviceIdentityName string = serviceIdentity.name
output serviceIdentityClientId string = serviceIdentity.properties.clientId
output serviceUrl string = empty(serviceImage) ? '' : 'https://${service!.properties.configuration.ingress.fqdn}'
