<#
.SYNOPSIS
    Turns a player's crash report into something readable: what went wrong, in which build, and the functions and lines.

.DESCRIPTION
    Reads it from Azure, from this machine's stand-in (run-service.ps1 -Stats), or from a file. The symbols are those package.ps1
    kept in Symbols when it made that build, so run this on the machine that packaged it. See etc\design\crash-reports.md.
    Needs the .NET 11 SDK. With -Azure it works as whoever is signed in to az, who must be who last ran deploy.ps1.

.EXAMPLE
    .\scripts\read-crash.ps1 -Azure -List

.EXAMPLE
    .\scripts\read-crash.ps1 latest -Azure

.EXAMPLE
    .\scripts\read-crash.ps1 D:\20270101-120000-1a2b3c4d.uecrash
#>
[CmdletBinding(DefaultParameterSetName = 'Read')]
param(
    # A report's name, as -List shows it, latest, or a file.
    [Parameter(Mandatory, Position = 0, ParameterSetName = 'Read')]
    [string] $Report,

    [Parameter(Mandatory, ParameterSetName = 'List')]
    [switch] $List,

    [switch] $Azure,

    # Where symbols are, if not in this repository's Symbols.
    [string] $Symbols = (Join-Path $PSScriptRoot '..\Symbols')
)

$ErrorActionPreference = 'Stop'

$Project = Join-Path $PSScriptRoot '..\src\CrashReader'
$Storage = 'sweepsnipe-storage'
$IsFile = $Report -and (Test-Path -LiteralPath $Report -PathType Leaf)
try {
    if ($IsFile) { $Report = (Resolve-Path -LiteralPath $Report).ProviderPath }
    elseif ($Azure) {
        $env:CRASH_STORAGE = az storage account list --resource-group 'sweepsnipe-rg' --query '[0].primaryEndpoints.blob' --output tsv
        if ($LASTEXITCODE -ne 0 -or -not $env:CRASH_STORAGE) { throw "Couldn't find the storage on Azure." }
        $env:CRASH_AZURE = '1'
    }
    else {
        $Accounts = docker inspect $Storage --format '{{range .Config.Env}}{{println .}}{{end}}' | Where-Object { $_ -like 'AZURITE_ACCOUNTS=*' }
        if ($LASTEXITCODE -ne 0 -or -not $Accounts) { throw "There's no container $Storage. Start it with run-service.ps1 -Stats, or use -Azure." }
        $Name, $Key = ($Accounts -replace '^AZURITE_ACCOUNTS=', '') -split ':', 2
        $Port = (docker port $Storage 10000 | Select-Object -First 1) -replace '^.*:', ''
        $env:CRASH_STORAGE = "DefaultEndpointsProtocol=http;AccountName=$Name;AccountKey=$Key;BlobEndpoint=http://127.0.0.1:$Port/$Name"
    }
    $Arguments = if ($List) { @('list') } else { @('read', $Symbols, (Join-Path ([IO.Path]::GetTempPath()) 'SweepSnipeSymbols'), $Report) }
    dotnet run --project $Project --verbosity quiet -- @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Reading crash reports failed." }
}
finally {
    $env:CRASH_STORAGE = $env:CRASH_AZURE = $null
}
