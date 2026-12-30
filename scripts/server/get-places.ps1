<#
.SYNOPSIS
    Downloads the file the match service looks up in where players are, for the dots on the globe.

.DESCRIPTION
    It's DB-IP's City Lite (https://db-ip.com/db/download/ip-to-city-lite): 60 MB, or 125 MB unpacked, free under
    CC BY 4.0, for which the game's search screen names them. There's a new one each month, as addresses move.
    It goes to src\MatchService\Data\places.mmdb, which isn't in the repository but does go into the service's image.
    run-service.ps1 -Stats and deploy.ps1 run this. Does nothing if the file is from this month. If the download fails the old
    one will do, and without any the service works, but counts nobody's place.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$Path = Join-Path $PSScriptRoot '..\..\src\MatchService\Data\places.mmdb'
$Month = (Get-Date).ToUniversalTime().ToString('yyyy-MM')
if ((Test-Path $Path) -and (Get-Item $Path).LastWriteTimeUtc.ToString('yyyy-MM') -eq $Month) {
    return
}
New-Item -ItemType Directory -Force (Split-Path $Path) | Out-Null
$Packed = "$Path.gz"
$Unpacked = "$Path.new"
try {
    Write-Host "Downloading where addresses are, from DB-IP..."
    Invoke-WebRequest "https://download.db-ip.com/free/dbip-city-lite-$Month.mmdb.gz" -OutFile $Packed
    $From = [System.IO.Compression.GZipStream]::new([System.IO.File]::OpenRead((Resolve-Path $Packed)), [System.IO.Compression.CompressionMode]::Decompress)
    try {
        $To = [System.IO.File]::Create((Join-Path (Resolve-Path (Split-Path $Path)) 'places.mmdb.new'))
        try { $From.CopyTo($To) } finally { $To.Dispose() }
    }
    finally {
        $From.Dispose()
    }
    Move-Item -Force $Unpacked $Path
}
catch {
    # The month's file can be late, too.
    Write-Warning "Couldn't get $Month's file: $($_.Exception.Message)"
}
finally {
    Remove-Item $Packed, $Unpacked -ErrorAction SilentlyContinue
}
