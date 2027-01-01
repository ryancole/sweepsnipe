<#
.SYNOPSIS
    Makes the MetaSounds in /Game/SweepSnipe/Audio from their scripts, such as scripts/editor/create_footstep.py.

.DESCRIPTION
    Deletes each one's file first, as the engine can't build over a MetaSound, and runs the editor once, out of sight. Takes about 20 s
    each. Close the editor first: it has them all loaded. The log is Saved\Logs\CreateMetaSound.log.

.EXAMPLE
    .\scripts\create-metasounds.ps1
#>
[CmdletBinding()]
param(
    # Just these, such as MS_Ricochet.
    [string[]] $Only,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe')).Path
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$Log = Join-Path $ProjectDir 'Saved\Logs\CreateMetaSound.log'

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) { throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>." }
}

# What each script makes.
$Sounds = [ordered] @{
    'create_footstep.py' = 'MS_Footstep'
    'create_metal_footstep.py' = 'MS_FootstepMetal'
    'create_wood_footstep.py' = 'MS_FootstepWood'
    'create_earth_footstep.py' = 'MS_FootstepEarth'
    'create_rifle_report.py' = 'MS_RifleReport'
    'create_rifle_cycle.py' = 'MS_RifleCycle'
    'create_ricochet.py' = 'MS_Ricochet'
    'create_world_impact.py' = 'MS_WorldImpact'
    'create_metal_impact.py' = 'MS_ImpactMetal'
    'create_wood_impact.py' = 'MS_ImpactWood'
    'create_earth_impact.py' = 'MS_ImpactEarth'
    'create_near_miss.py' = 'MS_NearMiss'
}
$Only = @($Only -split ',' | Where-Object { $_ }) # A list from another shell comes as one string.
$Unknown = $Only | Where-Object { $_ -notin $Sounds.Values }
if ($Unknown) { throw "No such MetaSound: $($Unknown -join ', '). There are: $($Sounds.Values -join ', ')" }
foreach ($Name in $Sounds.Keys | Where-Object { -not $Only -or $Sounds[$_] -in $Only }) {
    $Asset = Join-Path $ProjectDir "Content\SweepSnipe\Audio\$($Sounds[$Name]).uasset"
    $Before = if (Test-Path $Asset) { [IO.File]::ReadAllBytes($Asset) }
    Remove-Item $Asset, $Log -ErrorAction SilentlyContinue
    $Script = (Join-Path $PSScriptRoot "editor\$Name") -replace '\\', '/'
    # With sound: without, the engine leaves out part of saving a MetaSound. As in launch.ps1, the open editor's MCP server keeps its port.
    $Editor = Start-Process (Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor.exe') -PassThru -ArgumentList "`"$ProjectFile`"",
        '-unattended', '-nosteam', '-NoSplash', '-RenderOffscreen', 'LOG=CreateMetaSound.log',
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        "-ExecCmds=`"py $Script`""
    try {
        Wait-Program $Name $Editor $Log -Minutes 5 -QuietMinutes 2 -Until 'METASOUND READY|RuntimeError|Traceback'
    }
    finally {
        if (-not $Editor.HasExited) { Stop-Process -Id $Editor.Id -Force }
        $Editor.WaitForExit() # Or the next would find the log and the assets still in use.
    }
    if (-not (Select-String $Log -Pattern 'METASOUND READY' -Quiet) -or -not (Test-Path $Asset)) {
        if ($Before) { [IO.File]::WriteAllBytes($Asset, $Before) }
        throw "$Name failed, and $($Sounds[$Name]) is as it was. See $Log."
    }
    Write-Output "Made $($Sounds[$Name])"
}
