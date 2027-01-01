<#
.SYNOPSIS
    Builds the project and runs its automation tests, saying in a few short lines how far along it is.

.DESCRIPTION
    Prints a line such as "Compile 40/80" or "Tests 100/142" at every -Step percent, then any errors or failed tests and how
    long it took. A run that crashes or hangs is stopped. Made for an agent to run in the background and pass the lines on in the chat. The exit code is 0 only if
    everything succeeded. Close the editor first, as it locks the files a build writes.
    The full output goes to Saved\Logs\CheckBuild.log and Saved\Logs\CheckTests.log.

.EXAMPLE
    .\scripts\check.ps1
    Build, then every test.

.EXAMPLE
    .\scripts\check.ps1 -SkipBuild -Tests SweepSnipe.Combat
    Only the combat tests, on the last build.
#>
[CmdletBinding()]
param(
    # Which tests to run: the start of their names.
    [string] $Tests = 'SweepSnipe',

    [switch] $SkipBuild,
    [switch] $SkipTests,

    # Percent between progress lines.
    [ValidateRange(1, 100)]
    [int] $Step = 25,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe')).Path
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$Logs = Join-Path $ProjectDir 'Saved\Logs'
New-Item -ItemType Directory -Force $Logs | Out-Null

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) { throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>." }
}

$script:Shown = 0
function Show-Progress([string] $What, [int] $Done, [int] $Total) {
    if ($Total -le 0) { return }
    $Reached = [math]::Floor(100 * $Done / $Total / $Step)
    if ($Reached -gt $script:Shown) {
        $script:Shown = $Reached
        Write-Output "$What $Done/$Total"
    }
}

if (-not $SkipBuild) {
    $Clock = [Diagnostics.Stopwatch]::StartNew()
    Write-Output 'Build: starting'
    $Log = Join-Path $Logs 'CheckBuild.log'
    Remove-Item $Log -ErrorAction SilentlyContinue
    $Build = Start-Process (Join-Path $EngineDir 'Engine\Build\BatchFiles\Build.bat') -PassThru -WindowStyle Hidden -RedirectStandardOutput $Log `
        -ArgumentList 'SweepSnipeEditor', 'Win64', 'Development', "`"-Project=$ProjectFile`"", '-WaitMutex'
    # Quiet while another build runs, and for a while when it links.
    Wait-Program 'The build' $Build $Log -Minutes 60 -QuietMinutes 10 -Fatal '' -OnLine {
        param($Line)
        if ($Line -match '^\[(\d+)/(\d+)\]') { Show-Progress 'Compile' $Matches[1] $Matches[2] }
        elseif ($Line -match '\berror\b.*:|^ERROR|: error ') { Write-Output $Line }
    }
    if ($Build.ExitCode -ne 0) {
        Write-Output "Build FAILED after $([int] $Clock.Elapsed.TotalSeconds) s"
        exit 1
    }
    Write-Output "Build: done in $([int] $Clock.Elapsed.TotalSeconds) s"
}

if (-not $SkipTests) {
    $Clock = [Diagnostics.Stopwatch]::StartNew()
    Write-Output 'Tests: Unreal is starting'
    $script:Shown = 0
    $Count = @{ Total = 0; Done = 0; Failed = 0; Finished = $false }
    $Log = Join-Path $Logs 'CheckTests.log'
    Remove-Item $Log -ErrorAction SilentlyContinue
    # As in launch.ps1: the open editor's MCP server keeps its port. The sound device is a silent one, which renders what tests play.
    $Editor = Start-Process (Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') -PassThru -WindowStyle Hidden -ArgumentList "`"$ProjectFile`"",
        '-unattended', '-nosteam', '-nullrhi', '-nosplash', '-DeterministicAudio', 'LOG=CheckTests.log',
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        "`"-ExecCmds=Automation RunTests $Tests;Quit`""
    Wait-Program 'The test run' $Editor $Log -Minutes 20 -QuietMinutes 4 -OnLine {
        param($Line)
        if ($Line -match 'Found (\d+) automation tests') { $Count.Total = [int] $Matches[1] }
        elseif ($Line -match 'Test Completed\. Result=\{(\w+)\}') {
            $Count.Done++
            if ($Matches[1] -ne 'Success') {
                $Count.Failed++
                Write-Output "FAILED: $Line"
            }
            Show-Progress 'Tests' $Count.Done $Count.Total
        }
        elseif ($Line -match 'TEST COMPLETE') { $Count.Finished = $true }
    }
    $Seconds = [int] $Clock.Elapsed.TotalSeconds
    if (-not $Count.Finished -or $Count.Total -eq 0 -or $Count.Done -lt $Count.Total) {
        Write-Output "Tests DIDN'T FINISH: $($Count.Done) of $($Count.Total) ran in $Seconds s. See $Log"
        exit 1
    }
    Write-Output "Tests: $($Count.Done - $Count.Failed) of $($Count.Total) passed in $Seconds s"
    if ($Count.Failed) { exit 1 }
}
exit 0
