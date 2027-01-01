<#
.SYNOPSIS
    Makes the Niagara effects in /Game/SweepSnipe/Effects from scripts/editor/create_effects.py.

.DESCRIPTION
    Runs the editor twice, out of sight: to make the effects, then to compile and save them again, as the first saves an older
    compile (scripts/editor/niagara_tools.py). Takes about a minute. Close the editor first if it has one of the effects open. The
    logs are Saved\Logs\CreateEffects.log and CompileEffects.log.

.EXAMPLE
    .\scripts\create-effects.ps1
#>
[CmdletBinding()]
param(
    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe')).Path
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$Script = (Join-Path $PSScriptRoot 'editor\create_effects.py') -replace '\\', '/'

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
        '-unattended', '-nosteam', '-nosound', '-NoSplash', '-RenderOffscreen', '-EnablePlugins=NiagaraToolsets', "LOG=$LogName",
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        "-ExecCmds=`"py $Script`"") + $Arguments)
    $Result = @{ Done = $false }
    Wait-Program $What $Editor $Log -Minutes 8 -QuietMinutes 3 -OnLine {
        param($Line)
        if ($Line -match 'EFFECT (READY|COMPILED|LASTS): (.*)') { Write-Output "$($Matches[1].ToLower()): $($Matches[2])" }
        elseif ($Line -match 'EFFECTS DONE') { $Result.Done = $true }
        elseif ($Line -match '^\w*(Error|RuntimeError): ') { Write-Output $Line }
    }
    if (-not $Result.Done) { throw "$What failed. See $Log." }
}

Invoke-Editor 'Making the effects' 'CreateEffects.log' @()
Invoke-Editor 'Compiling the effects' 'CompileEffects.log' @('-CompileEffects', '-ini:Engine:[SystemSettings]:fx.ForceCompileOnLoad=1')
