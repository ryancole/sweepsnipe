<#
.SYNOPSIS
    Deletes old Docker images and build leftovers of this repository, to free disk space.

.DESCRIPTION
    Only touches what a script here can make again:
      - Docker images of the server and match service, except latest, the current commit's and any a container uses.
        Copies that were pushed stay in the registry.
      - Docker's build cache of the server image. Other projects' images and cache are left alone, and so is Epic's
        engine image.
      - What packaging leaves: cooked and staged files, the packaged game's own build, unpacked games in Packaged\ and
        every zip there but the newest.
      - Logs, crash reports and match containers that have ended, once they're old enough.
    The editor's build stays, so the editor can be open and the game still launches.
    Symbols\ stays: players' crash reports can't be read without it, and it can't be made again.
    Saved\ also holds sounds being worked on, screenshots and autosaves. Those are never touched.

.EXAMPLE
    .\scripts\cleanup.ps1 -WhatIf
    Lists what would go, and deletes nothing.

.EXAMPLE
    .\scripts\cleanup.ps1

.EXAMPLE
    .\scripts\cleanup.ps1 -All
    Also the editor's build, Visual Studio's cache and the match service's build. The editor must be closed, and the
    next launch needs launch.ps1 -Build, which compiles everything.
#>
[CmdletBinding()]
param(
    # Also delete what everyday work uses and has to be built again.
    [switch] $All,

    # Logs and crash reports newer than this stay.
    [ValidateRange(0, 365)]
    [int] $KeepDays = 3,

    [switch] $SkipDocker,

    [switch] $WhatIf
)

$ErrorActionPreference = 'Stop'

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Project = Join-Path $Root 'src\SweepSnipe'
$Commit = git -C $Root rev-parse --short HEAD
if ($LASTEXITCODE -ne 0) { throw "Git can't read $Root." }
$Cutoff = (Get-Date).AddDays(-$KeepDays)
$script:Freed = 0L
$script:Failed = 0

function Get-Size([string] $Path) {
    if (Test-Path -LiteralPath $Path -PathType Leaf) { return (Get-Item -LiteralPath $Path -Force).Length }
    $Options = [IO.EnumerationOptions]::new()
    $Options.RecurseSubdirectories = $true
    $Options.AttributesToSkip = 'ReparsePoint'
    $Size = 0L
    foreach ($File in [IO.DirectoryInfo]::new($Path).EnumerateFiles('*', $Options)) { $Size += $File.Length }
    $Size
}

function Format-Size([long] $Bytes) { '{0,9:N1} MB' -f ($Bytes / 1MB) }

# Deletes files and folders in this repository that Git ignores, and refuses anything else.
function Remove-Leftover([string] $What, [string[]] $Paths) {
    $Size = 0L
    $Count = 0
    foreach ($Path in $Paths | Where-Object { $_ -and (Test-Path -LiteralPath $_) }) {
        $Full = (Get-Item -LiteralPath $Path -Force).FullName
        if (-not $Full.StartsWith("$Root\", [StringComparison]::OrdinalIgnoreCase)) { throw "$Full isn't in this repository." }
        git -C $Root check-ignore --quiet -- $Full
        if ($LASTEXITCODE -ne 0 -or (git -C $Root ls-files -- $Full | Select-Object -First 1)) { throw "Git doesn't ignore $Full, so it stays." }

        $ItemSize = Get-Size $Full
        if (-not $WhatIf) {
            try { Remove-Item -LiteralPath $Full -Recurse -Force }
            catch {
                Write-Warning "Couldn't delete all of ${Full}: $($_.Exception.Message)"
                $script:Failed++
                if (Test-Path -LiteralPath $Full) { $ItemSize -= Get-Size $Full }
            }
        }
        $Size += $ItemSize
        $Count++
    }
    if ($Count -gt 0) {
        $script:Freed += $Size
        Write-Host "$(Format-Size $Size)  $What"
    }
}

function Get-Old([string] $Folder, [string] $Filter = '*') {
    if (Test-Path $Folder) { Get-ChildItem $Folder -Filter $Filter -Force | Where-Object LastWriteTime -lt $Cutoff | ForEach-Object FullName }
}

$Busy = Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -match 'AutomationTool|UnrealBuildTool|RunUAT|BuildCookRun' -and $_.ProcessId -ne $PID }
$Open = Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%' or Name like 'SweepSnipe%' or Name='devenv.exe'"
if (-not $WhatIf) {
    if ($Busy) { throw "A build is running (process $($Busy.ProcessId -join ', ')). Try again once it's done." }
    if ($All -and $Open) { throw "Close these first, as -All deletes what they use: $(($Open | ForEach-Object { "$($_.Name) ($($_.ProcessId))" }) -join ', ')." }
}

Write-Host ($WhatIf ? 'Would delete:' : 'Deleting:')

# Packaging.
Remove-Leftover 'Cooked and staged files' (@('Saved\Cooked', 'Saved\StagedBuilds', 'Saved\Shaders', 'Saved\ShaderDebugInfo', 'Saved\MaterialStats', 'Intermediate\Staging') | ForEach-Object { Join-Path $Project $_ })
# With -All it goes along with the editor's.
Remove-Leftover "The packaged game's build" @(if (-not $All) {
    Join-Path $Project 'Intermediate\Build\Win64\x64\SweepSnipe'
    Join-Path $Project 'Intermediate\Build\Win64\x64\UnrealGame'
    Get-ChildItem (Join-Path $Project 'Binaries\Win64') -File -ErrorAction SilentlyContinue |
        Where-Object Name -match '^SweepSnipe(-Win64-\w+)?\.' | ForEach-Object FullName
})
$Packaged = Join-Path $Root 'Packaged'
$SteamBuild = Join-Path $Packaged 'Steam\build.txt'
# upload-steam.ps1 -SkipPackage can still upload the current commit's.
$KeepSteam = (Test-Path $SteamBuild) -and (Get-Content $SteamBuild -Raw).Trim().EndsWith(" $Commit")
Remove-Leftover 'Unpacked games in Packaged' @(
    Join-Path $Packaged 'Shipping'
    Join-Path $Packaged 'Development'
    if (-not $KeepSteam) { Join-Path $Packaged 'Steam' }
)
Remove-Leftover 'Zips in Packaged but the newest' @(Get-ChildItem $Packaged -Filter 'SweepSnipe-*.zip' -File -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -Skip 1 | ForEach-Object FullName)

# Records of earlier runs.
Remove-Leftover "Logs and crash reports older than $KeepDays days" @(
    Get-Old (Join-Path $Project 'Saved\Logs')
    Get-Old (Join-Path $Project 'Saved\Crashes')
    Get-Old (Join-Path $Project 'Saved\Config\CrashReportClient')
)
Remove-Leftover "Python's caches" @(Get-ChildItem (Join-Path $Root 'scripts') -Directory -Recurse -Filter '__pycache__' | ForEach-Object FullName)

if ($All) {
    Remove-Leftover "The editor's and the packaged game's build" (@('Intermediate', 'Binaries', 'DerivedDataCache', 'Plugins\VisualStudioTools\Binaries', 'Plugins\VisualStudioTools\Intermediate') | ForEach-Object { Join-Path $Project $_ })
    Remove-Leftover "Visual Studio's cache" @(Join-Path $Project '.vs')
    Remove-Leftover "The match service's build" (@('MatchService\bin', 'MatchService\obj', 'MatchService.Tests\bin', 'MatchService.Tests\obj') | ForEach-Object { Join-Path $Root "src\$_" })
}
Write-Host "$(Format-Size $script:Freed)  in files"

if (-not $SkipDocker) {
    docker version --format '{{.Server.Version}}' 2>&1 | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "Docker isn't running, so its images and cache stay."
        $script:Failed++
    }
    else {
        Write-Host ''
        Write-Host ($WhatIf ? 'Would delete from Docker:' : 'Deleting from Docker:')

        # Match servers that have ended. Running ones, and the service, stay.
        foreach ($Line in docker ps --all --filter label=sweepsnipe.code --filter status=exited --filter status=dead --format '{{.ID}} {{.Names}}') {
            $Id, $Name = $Line -split ' '
            Write-Host "  Container $Name"
            if (-not $WhatIf) { docker rm $Id | Out-Null }
        }

        $Containers = @(docker ps --all --quiet)
        $Used = @(if ($Containers) { docker inspect $Containers --format '{{.Image}}' })
        # Docker lists untagged images only when asked for them.
        $Images = @(docker images --no-trunc --format '{{json .}}'; docker images --no-trunc --filter dangling=true --format '{{json .}}') | ConvertFrom-Json | Sort-Object ID, Repository, Tag -Unique
        $Stale = foreach ($Image in $Images) {
            if ($Image.ID -in $Used) { continue }
            if ($Image.Repository -match '(^|/)sweepsnipe-(server|match-service)$' -and $Image.Tag -ne '<none>') {
                if ($Image.Tag -ne 'latest' -and $Image.Tag -notmatch "^$Commit(-|$)") {
                    [pscustomobject]@{ Ref = "$($Image.Repository):$($Image.Tag)"; Size = $Image.Size }
                }
            }
            elseif ($Image.Tag -eq '<none>') {
                # Untagged by a later build. Tell ours from other projects' by what's in them.
                $Author = docker image inspect $Image.ID --format '{{index .Config.Labels "org.opencontainers.image.authors"}}'
                $IsServer = (docker history --no-trunc --format '{{.CreatedBy}}' $Image.ID) -match '/home/ue4/dist/LinuxServer'
                if ($Author -eq 'MatchService' -or $IsServer) {
                    [pscustomobject]@{ Ref = $Image.ID; Size = $Image.Size }
                }
            }
        }
        foreach ($Image in $Stale) {
            Write-Host "  Image $($Image.Ref) ($($Image.Size))"
            if (-not $WhatIf) {
                docker rmi $Image.Ref | Out-Null
                if ($LASTEXITCODE -ne 0) { $script:Failed++ }
            }
        }

        # The project is copied in whole, so any change to it makes the cached steps after that useless.
        $Ours = '/home/ue4/(project|dist)|scripts/server/entrypoint\.sh'
        $Cache = @(docker buildx du --format json | ConvertFrom-Json | Where-Object { $_.Description -match $Ours -and $_.Reclaimable })
        Write-Host "  Build cache: $($Cache.Count) steps of the server image"
        if (-not $WhatIf) {
            # Newest first, as a step can't go before those that build on it.
            foreach ($Step in $Cache | Sort-Object CreatedAt -Descending) {
                docker buildx prune --force --filter "id=$($Step.ID)" | Out-Null
                if ($LASTEXITCODE -ne 0) { $script:Failed++ }
            }
        }
        Write-Host ''
        docker system df
    }
}

if ($script:Failed -gt 0) {
    Write-Warning "$script:Failed things couldn't be deleted or checked: see above."
    exit 1
}
