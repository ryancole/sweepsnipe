<#
.SYNOPSIS
    Says what the maps and props are made of, with scripts/editor/set_surfaces.py.

.DESCRIPTION
    Runs the editor once, out of sight. Run it after building a map or a prop. Takes a few minutes. Close the editor first. The log is
    Saved\Logs\SetSurfaces.log. See etc/design/surfaces.md.

.EXAMPLE
    .\scripts\set-surfaces.ps1
#>
[CmdletBinding()]
param(
    # Just the collision of these meshes, such as SM_Prop_Crate. Every material is done either way.
    [string[]] $Only,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
$Only = @($Only -split ',' | Where-Object { $_ }) # A list from another shell comes as one string.
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe')).Path
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$Script = (Join-Path $PSScriptRoot 'editor\set_surfaces.py') -replace '\\', '/'

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) { throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>." }
}

function Invoke-Editor([string] $What, [string] $LogName, [string[]] $Arguments) {
    $Log = Join-Path $ProjectDir "Saved\Logs\$LogName"
    Remove-Item $Log -ErrorAction SilentlyContinue
    # As in launch.ps1: the open editor's MCP server keeps its port.
    $Editor = Start-Process (Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor.exe') -PassThru -ArgumentList (@("`"$ProjectFile`"",
        '-unattended', '-nosteam', '-nosound', '-NoSplash', '-RenderOffscreen', '-EnablePlugins=GeometryScripting', "LOG=$LogName",
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        "-ExecCmds=`"py $Script`"") + $Arguments)
    $Result = @{ Done = $false }
    Wait-Program $What $Editor $Log -Minutes 15 -QuietMinutes 5 -OnLine {
        param($Line)
        if ($Line -match 'SURFACES: (.*)') { Write-Output $Matches[1] }
        elseif ($Line -match 'SURFACES DONE') { $Result.Done = $true }
        elseif ($Line -match 'SURFACES FAILED') { Write-Output $Line }
    }
    if (-not $Result.Done) { throw "$What failed. See $Log." }
}

Invoke-Editor 'Setting the surfaces' 'SetSurfaces.log' @($Only ? "-Only=$($Only -join '+')" : @())
