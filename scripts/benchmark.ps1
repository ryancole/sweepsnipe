<#
.SYNOPSIS
    Measures how fast the game draws each map, by playing a recorded duel between two bots through the eyes of one.

.DESCRIPTION
    Every run draws the same 25 s of a match, so runs from before and after a change can be compared. The first run on a map records
    its match, which takes a few minutes, as Saved\Demos\Bench-<map>.replay. Results go to Saved\Benchmark\<label>\: the
    engine's CSV profile of each map, what each pass costs the graphics card, and a table of milliseconds per frame.
    It runs the project through the editor's binary, so build SweepSnipeEditor first. Leave the machine alone meanwhile.
    The processor's times are higher than a packaged game's; the graphics card's are about the same.

.EXAMPLE
    .\scripts\benchmark.ps1 -Label before
    Every map at Ultra, 2560 x 1440.

.EXAMPLE
    .\scripts\benchmark.ps1 -Label nolumen -Map Drydock -CVars 'r.DynamicGlobalIlluminationMethod=0'
    One map with a console variable changed.

.EXAMPLE
    .\scripts\benchmark.ps1 -Label before -Shots
    Instead, saves pictures of four moments on each map, and what the graphics card spent its time on at each (in <map>-Shots.log).
#>
[CmdletBinding()]
param(
    # A name for the results' folder.
    [Parameter(Mandatory)]
    [string] $Label,

    [ValidateSet('Drydock', 'Farfield', 'Ropeway', 'Spillway')]
    [string[]] $Map = @('Drydock', 'Farfield', 'Ropeway', 'Spillway'),

    [ValidateSet('Low', 'Medium', 'High', 'Ultra')]
    [string] $Quality = 'Ultra',

    [int] $ResX = 2560,
    [int] $ResY = 1440,

    # NVIDIA Reflex. Off unless asked for, as runs from before the game had it.
    [ValidateSet('Off', 'On', 'Boost')]
    [string] $LowLatency = 'Off',

    # Binaural sound, for headphones.
    [switch] $Binaural,

    # How many play in the match: 2 to 8. Each number has its own recording.
    [ValidateRange(2, 8)]
    [int] $Bots = 2,

    # Also measure what sound costs the processor: <map>-sound.csv.
    [switch] $Sound,

    # Console variables to set, as name=value.
    [string[]] $CVars = @(),

    # Take pictures and GPU profiles rather than measure frames.
    [switch] $Shots,

    # Record the matches again. Results from before can't be compared with those after.
    [switch] $Record,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..\src\SweepSnipe')).Path
$ProjectFile = Join-Path $ProjectDir 'SweepSnipe.uproject'
$Demos = Join-Path $ProjectDir 'Saved\Demos'
$Output = Join-Path $ProjectDir "Saved\Benchmark\$Label"
New-Item -ItemType Directory -Force $Output | Out-Null
$Prefix = if ($Bots -eq 2) { 'Bench' } else { "Bench$Bots" }

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) { throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>." }
}
$Editor = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor.exe'
# As in launch.ps1: the open editor's MCP server keeps its port.
$Common = @("`"$ProjectFile`"", '-unattended', '-nosteam', '-NoSplash',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')

function Invoke-Recording([string] $Name) {
    Write-Host "Recording a match on $Name..."
    $Log = Join-Path $ProjectDir "Saved\Logs\BenchRecord$Name.log"
    Remove-Item $Log -ErrorAction SilentlyContinue
    $Server = Start-Process $Editor -PassThru -WindowStyle Hidden -ArgumentList ($Common + @(
        "/Game/Maps/$Name`?Bots=$Bots", '-server', '-port=7801', "LOG=BenchRecord$Name.log", '-RecordReplays'))
    try {
        Wait-Program "Recording $Name" $Server $Log -Minutes 15 -QuietMinutes 4 -Until 'LogSweepSnipeRecorder: Recorded'
        # The first one: the bots go on to play another.
        $First = (Select-String -Path $Log -Pattern 'LogSweepSnipeRecorder: Recording (\S+)')[0].Matches[0].Groups[1].Value
        Copy-Item (Join-Path $Demos "$First.replay") (Join-Path $Demos "$Prefix-$Name.replay") -Force
    }
    finally {
        if (-not $Server.HasExited) { Stop-Process -Id $Server.Id -Force }
    }
}

# Settings of its own for every run: the game would save the quality into the player's, and start the next run from it.
$Level = [array]::IndexOf(@('Low', 'Medium', 'High', 'Ultra'), $Quality)
$Groups = 'ViewDistance', 'AntiAliasing', 'Shadow', 'GlobalIllumination', 'Reflection', 'PostProcess', 'Texture', 'Effects', 'Foliage', 'Shading', 'Landscape'
$Settings = Join-Path $Output 'GameUserSettings.ini'
$SettingsText = @('[ScalabilityGroups]', 'sg.ResolutionQuality=0') + @($Groups | ForEach-Object { "sg.$($_)Quality=$Level" }) +
    @('[/Script/SweepSnipe.PlayerSettings]', "LowLatency=$LowLatency", "bBinaural=$Binaural")
$Commands = @('t.MaxFPS 0', 'r.VSync 0', 'r.GPUCsvStatsEnabled 1') + @($CVars | ForEach-Object { $_ -replace '=', ' ' }) + @(if ($Sound) { 'CsvCategory Audio Enable' })

$Rows = foreach ($Name in $Map) {
    if ($Record -or -not (Test-Path (Join-Path $Demos "$Prefix-$Name.replay"))) { Invoke-Recording $Name }
    $Csv = Join-Path $Output "$Name.csv"
    $Mode = if ($Shots) { "-ReplayShots=$Output" } else { "-ReplayBenchmark=$Csv" }
    $LogName = "Bench$Name.log"
    if (-not $Shots) { Remove-Item $Csv -ErrorAction SilentlyContinue }
    Set-Content $Settings $SettingsText
    $Log = Join-Path $ProjectDir "Saved\Logs\$LogName"
    Remove-Item $Log -ErrorAction SilentlyContinue
    $Game = Start-Process $Editor -PassThru -ArgumentList ($Common + @('/Game/Maps/MainMenu', '-game', '-windowed', "-ResX=$ResX", "-ResY=$ResY",
        '-WinX=0', '-WinY=0', "-GameUserSettingsINI=$Settings", "-Replay=$Prefix-$Name", $Mode, "LOG=$LogName", "-ExecCmds=`"$($Commands -join ', ')`""))
    Wait-Program "The game on $Name" $Game $Log -Minutes 15 -QuietMinutes 4
    Copy-Item $Log (Join-Path $Output "$Name$($Shots ? '-Shots' : '').log")
    if ($Shots) { continue }
    if (-not (Test-Path $Csv)) { throw "No results for ${Name}: see $Output\$Name.log." }

    # Columns that first appear during the run are only named in the second list, near the end.
    $Columns = @()
    $Frames = [Collections.Generic.List[string[]]]::new()
    foreach ($Line in [IO.File]::ReadLines($Csv)) {
        if ($Line.StartsWith('EVENTS,')) { $Columns = $Line.Split(',') } elseif (-not $Line.StartsWith('[')) { $Frames.Add($Line.Split(',')) }
    }
    $Averages = @{}
    for ($Index = 0; $Index -lt $Columns.Count; $Index++) {
        if ($Columns[$Index] -notmatch '^GPU/|^(Frame|GameThread|RenderThread|RHIThread|GPU)Time$|^SweepSnipe/LatencyMs$') { continue }
        $Sum = 0.0
        foreach ($Row in $Frames) { if ($Index -lt $Row.Count -and $Row[$Index]) { $Sum += [double] $Row[$Index] } }
        $Averages[$Columns[$Index]] = [math]::Round($Sum / $Frames.Count, 2)
    }
    # Each pass on the graphics card, in ms, most expensive first. Not async compute, which r.RDG.AsyncCompute=0 turns off.
    $Averages.GetEnumerator() | Where-Object { $_.Key -like 'GPU/*' -and $_.Value -ge 0.02 } | Sort-Object Value -Descending |
        Select-Object @{ n = 'Pass'; e = { $_.Key.Substring(4) } }, @{ n = 'Ms'; e = { $_.Value } } | Export-Csv (Join-Path $Output "$Name-gpu.csv")
    if ($Sound) {
        # Each part of the mixer, in ms of work for each second of the match, over all its threads. Some are inside others.
        $Seconds = ($Frames | ForEach-Object { [double] $_[[array]::IndexOf($Columns, 'FrameTime')] } | Measure-Object -Sum).Sum / 1000
        0..($Columns.Count - 1) | Where-Object { $Columns[$_] -match '/Audio/|^Audio/' } | ForEach-Object {
            $Column = $_
            $Sum = ($Frames | ForEach-Object { if ($Column -lt $_.Count -and $_[$Column]) { [double] $_[$Column] } } | Measure-Object -Sum).Sum
            [pscustomobject] @{ Part = $Columns[$Column]; MsPerSecond = [math]::Round($Sum / $Seconds, 3) }
        } | Sort-Object MsPerSecond -Descending | Export-Csv (Join-Path $Output "$Name-sound.csv")
    }
    $Index = [array]::IndexOf($Columns, 'FrameTime')
    $Slowest = [double[]] @(foreach ($Row in $Frames) { $Row[$Index] })
    [array]::Sort($Slowest)
    [array]::Reverse($Slowest)
    $Average = $Averages['FrameTime']
    [pscustomobject] @{
        Map = $Name; Frames = $Frames.Count; Fps = [math]::Round(1000 / $Average); Frame = $Average
        P99 = [math]::Round($Slowest[[int] ($Slowest.Count * 0.01)], 2)
        Game = $Averages['GameThreadTime']; Render = $Averages['RenderThreadTime']
        Rhi = $Averages['RHIThreadTime']; Gpu = $Averages['GPUTime']
        Latency = $Averages['SweepSnipe/LatencyMs'] # Start of the simulation until drawn. 0 without an NVIDIA card.
    }
}
if ($Rows) {
    $Rows | Export-Csv (Join-Path $Output 'summary.csv')
    $Rows | Format-Table -AutoSize
}
Write-Host "In $Output"
