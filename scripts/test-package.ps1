<#
.SYNOPSIS
    Packages the game and tests it as players get it: whether it starts, plays a match with its server, and reports crashes.

.DESCRIPTION
    Run it before a release. It prints a few short lines, stops at the first thing that's wrong, and its exit code is 0 only if
    everything was right. See etc\design\package-tests.md.

      Boot      The Development build reaches the main menu, with no crash, fatal error or ensure, and has every map.
      Match     It joins the server, in Docker, and plays a duel against a bot to its end. Both shut down cleanly.
      Shipping  The Shipping build starts, stays up and can be closed.
      Crash     It's crashed on purpose, and its report arrives at a match service on this machine, naming the line. It's not
                sent to one whose certificate is no good.
      Ensure    An ensure in the Development build, which doesn't stop it, isn't reported without asking.
      Server    The server is crashed on purpose, and its report arrives too, naming the line.

    Nothing reaches Steam, Azure or this machine's own match service, and the game's settings here stay as they are. Windows of the
    game open meanwhile. Needs Docker, the .NET 11 SDK and about 5 GB of disk.
    Full output is in src\SweepSnipe\Saved\PackageTest, until the next run.

.EXAMPLE
    .\scripts\test-package.ps1
    Packages the game twice and builds the server, where that isn't done yet for the code as it is, then runs every test.

.EXAMPLE
    .\scripts\test-package.ps1 -SkipPackage
    Tests what's in Packaged and the server image that are there. They must be from the same code as each other.

.EXAMPLE
    .\scripts\test-package.ps1 -SkipPackage -Tests Shipping, Crash
#>
[CmdletBinding()]
param(
    [switch] $SkipPackage,

    [ValidateSet('Boot', 'Match', 'Shipping', 'Crash', 'Ensure', 'Server')]
    [string[]] $Tests = @('Boot', 'Match', 'Shipping', 'Crash', 'Ensure', 'Server'),

    [string] $ServerImage = 'sweepsnipe-server:latest',

    # Map the match is on.
    [ValidatePattern('^\w+$')]
    [string] $Map = 'Drydock',

    # As for package.ps1.
    [switch] $SkipEditorBuild,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectFile = Join-Path $Root 'src\SweepSnipe\SweepSnipe.uproject'
$Work = Join-Path $Root 'src\SweepSnipe\Saved\PackageTest'
$Packaged = Join-Path $Root 'Packaged'
$Clock = [Diagnostics.Stopwatch]::StartNew()
$Container = 'sweepsnipe-package-test'
$NeedsDevelopment = [bool] ($Tests | Where-Object { $_ -in 'Boot', 'Match', 'Ensure' })
$NeedsServer = [bool] ($Tests | Where-Object { $_ -in 'Match', 'Server' })
$Started = [Collections.Generic.List[Diagnostics.Process]]::new()

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) { throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>." }
}

function Get-FreePort([switch] $Udp) {
    $Socket = if ($Udp) { [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback, 0)) } else { [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0) }
    try {
        if (-not $Udp) { $Socket.Start() }
        ($Udp ? $Socket.Client.LocalEndPoint : $Socket.LocalEndpoint).Port
    }
    finally { $Socket.Dispose() }
}

# Runs a script or program with its output in a log, and throws if it fails.
function Invoke-Logged([string] $What, [string] $Program, [string[]] $Arguments, [double] $Minutes, [double] $QuietMinutes, [string] $Name, [scriptblock] $OnLine, [string] $Fatal = '') {
    $Log = Join-Path $Work "$Name.log"
    $Process = Start-Process $Program -PassThru -WindowStyle Hidden -RedirectStandardOutput $Log -RedirectStandardError "$Log.errors" -ArgumentList $Arguments
    $Started.Add($Process)
    Wait-Program $What $Process $Log -Minutes $Minutes -QuietMinutes $QuietMinutes -Fatal $Fatal -OnLine $OnLine
    if ($Process.ExitCode -ne 0) { throw "$What failed (exit code $($Process.ExitCode)). See $Log." }
}

function Get-ServerSource {
    $Source = docker image inspect $ServerImage --format '{{index .Config.Labels "sweepsnipe.source"}}' 2>$null
    if ($LASTEXITCODE -eq 0) { $Source }
}

function Get-GameSource([string] $Configuration) {
    $File = Join-Path $Packaged "$Configuration\source.txt"
    if (Test-Path $File) { (Get-Content $File -Raw).Trim() }
}

# The settings of a game that's tested, in a folder of its own, so that it neither reads nor changes this machine's.
function New-UserDir([string] $Name, [string] $CrashUrl) {
    $Dir = Join-Path $Work $Name
    New-Item -ItemType Directory -Force "$Dir\Saved\Config\Windows" | Out-Null
    Set-Content "$Dir\Saved\Config\Windows\Engine.ini" "[CrashReportClient]`nDataRouterUrl=`"$CrashUrl`""
    $Dir
}

# Plays the Development build through Gauntlet.
function Invoke-Gauntlet([string] $Name, [string] $Controller, [string[]] $GameArguments, [int] $Seconds) {
    $Temp = Join-Path $Work $Name
    # A crash here would be reported to the real service: unattended games don't ask. Gauntlet drops settings that are empty.
    $Game = @("-gauntlet=$Controller", '-nosteam', "-MatchService=$Nowhere", "-ini:Engine:[CrashReportClient]:DataRouterUrl=$Nowhere/crashes") + $GameArguments
    $Arguments = 'RunUnreal', "`"-project=$ProjectFile`"", "`"-build=$(Join-Path $Packaged 'Development')`"", '-platform=Win64', '-configuration=Development',
        '-test=DefaultTest', '-FailOnEnsures', '-MaxRetries=0', "-MaxDuration=$Seconds", '-windowed', '-ResX=1280', '-ResY=720', '-unattended', '-utf8output', '-noP4',
        "`"-tempdir=$Temp`"", "`"-logdir=$Temp\Logs`"", "`"-clientargs=$($Game -join ' ')`""
    $Failure = $null
    try {
        Invoke-Logged "The $Name test" (Join-Path $EngineDir 'Engine\Build\BatchFiles\RunUAT.bat') $Arguments -Minutes ($Seconds / 60 + 4) -QuietMinutes ($Seconds / 60 + 2) -Name $Name -OnLine {
            param($Line)
            if ($Line -match '^\[.*PACKAGE TEST: (.+)$') { Write-Output "  $($Matches[1])" }
        }
    }
    catch { $Failure = $_.Exception.Message }

    # Gauntlet says at length what went wrong. The game's own log has it in a line.
    $Log = Get-ChildItem $Temp -Recurse -File -Filter '*.log' -ErrorAction SilentlyContinue | Where-Object FullName -notlike '*\Logs\Gauntlet*' |
        Where-Object { Select-String -LiteralPath $_.FullName -Pattern 'LogInit' -Quiet } | Sort-Object LastWriteTime | Select-Object -Last 1
    $Lines = if ($Log) { Get-Content -LiteralPath $Log.FullName } else { @() }
    $Wrong = $Lines | Where-Object { $_ -match 'PACKAGE TEST FAILED: |Fatal error[:!]|=== Critical error: ===|Ensure condition failed|Unhandled Exception|LogSweepSnipeStart: Error' } | Select-Object -First 3
    if ($Wrong) { throw "The $Name test failed: $(($Wrong -replace '^\[[^\]]*\]\[[^\]]*\]', '') -join ' | ') See $($Log.FullName)." }
    if ($Failure) { throw $Failure }
    if (-not $Log) { throw "The $Name test left no log of the game in $Temp." }
    # Worth a look, but the engine has some that are harmless, so they don't fail the test.
    $Lines | Where-Object { $_ -cmatch '\]\w+: Error: ' } | Select-Object -Unique -First 5 | ForEach-Object {
        $Text = $_ -replace '^\[[^\]]*\]\[[^\]]*\]', ''
        Write-Output "  note: $($Text.Length -gt 160 ? $Text.Substring(0, 160) + '...' : $Text)"
    }
    if (-not ($Lines -match 'TEST COMPLETE\. EXIT CODE: 0')) { throw "The $Name test never finished. See $($Log.FullName)." }
}

# Starts the game by itself. Shipping has no log or console, so what it does has to be seen from outside.
function Start-Game([string] $UserDir, [string[]] $Arguments, [string] $Configuration = 'Shipping') {
    $Exe = Get-ChildItem (Join-Path $Packaged "$Configuration\Windows\SweepSnipe\Binaries\Win64") -Filter 'SweepSnipe*.exe' | Select-Object -First 1
    $Game = Start-Process $Exe.FullName -PassThru -ArgumentList (@("`"-UserDir=$UserDir\\`"", '-nosteam', "-MatchService=$Nowhere", '-windowed', '-ResX=1280', '-ResY=720') + $Arguments)
    $null = $Game.Handle # Or PowerShell forgets the exit code.
    $Started.Add($Game)
    $Game
}

function Test-Boot {
    Invoke-Gauntlet 'boot' 'SweepSnipeBootTest' @() 120
}

function Test-Match {
    $Port = Get-FreePort -Udp
    docker rm --force $Container 2>$null | Out-Null
    docker run --detach --init --name $Container --publish "127.0.0.1:${Port}:7777/udp" --env SWEEPSNIPE_ALLOW_ANYONE=1 `
        --env "MAP=/Game/Maps/$Map`?Bots=1?BotDifficulty=Hard?KillsToWin=2" --env EMPTY_EXIT_SECONDS=10 --env MAX_LIFE_SECONDS=900 $ServerImage | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Starting the server failed (exit code $LASTEXITCODE)." }
    $Deadline = (Get-Date).AddSeconds(90)
    while (-not ((docker logs $Container 2>&1) -match 'SWEEPSNIPE READY')) {
        if ((docker inspect $Container --format '{{.State.Running}}') -ne 'true') { throw "The server ended as it started: $((docker logs --tail 5 $Container 2>&1) -join ' | ')" }
        if ((Get-Date) -gt $Deadline) { throw "The server wasn't ready after 90 s: $((docker logs --tail 5 $Container 2>&1) -join ' | ')" }
        Start-Sleep -Milliseconds 500
    }
    Write-Output '  the server is ready'
    Invoke-Gauntlet 'match' 'SweepSnipeMatchTest' @("-TestServer=127.0.0.1:$Port") 420

    # Nobody is left, so the server ends by itself.
    $Deadline = (Get-Date).AddSeconds(60)
    while ((docker inspect $Container --format '{{.State.Running}}') -eq 'true') {
        if ((Get-Date) -gt $Deadline) { throw "The server was still running a minute after everyone had left." }
        Start-Sleep -Milliseconds 500
    }
    $Output = docker logs $Container 2>&1
    Set-Content "$Work\server-output.log" $Output
    $Code = docker inspect $Container --format '{{.State.ExitCode}}'
    docker rm $Container | Out-Null
    if ($Code -ne '0' -or $Output -match 'Signal \d+ caught|Fatal error|Assertion failed') { throw "The server didn't end well (exit code $Code): $(($Output | Select-Object -Last 5) -join ' | ')" }
    Write-Output '  the server ended by itself'
}

function Test-Shipping {
    $UserDir = New-UserDir 'shipping' ''
    $Game = Start-Game $UserDir @('-unattended')
    $Deadline = (Get-Date).AddSeconds(60)
    while (-not $Game.HasExited -and $Game.MainWindowHandle -eq 0) {
        if ((Get-Date) -gt $Deadline) { throw "The Shipping build had no window after 60 s." }
        Start-Sleep -Milliseconds 500
        $Game.Refresh()
    }
    # Long enough to be at the menu: the crash test shows that it gets there.
    if ($Game.WaitForExit(25000)) { throw "The Shipping build ended by itself (exit code $($Game.ExitCode)).$(Get-Crash $UserDir)" }
    $Game.Refresh()
    if (-not $Game.Responding) { throw "The Shipping build hangs." }
    Write-Output '  up for 25 s'
    if (-not $Game.CloseMainWindow()) { throw "The Shipping build has no window to close." }
    if (-not $Game.WaitForExit(20000)) { throw "The Shipping build didn't close within 20 s." }
    $Crash = Get-Crash $UserDir
    if ($Game.ExitCode -ne 0 -or $Crash) { throw "The Shipping build didn't close well (exit code $($Game.ExitCode)).$Crash" }
    Write-Output '  closed'
}

function Get-Crash([string] $UserDir) {
    $Context = Get-ChildItem "$UserDir\Saved\Crashes" -Recurse -Filter 'CrashContext.runtime-xml' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($Context) { " It crashed: $(([regex] '(?s)<ErrorMessage>(.*?)</ErrorMessage>').Match((Get-Content $Context.FullName -Raw)).Groups[1].Value.Trim()) See $($Context.DirectoryName)." }
}

# A match service on this machine that only takes crash reports, into the folder $Name. With a certificate nobody trusts, if asked.
function Start-Receiver([string] $Name, [switch] $BadCertificate) {
    $Dll = Join-Path $Root 'src\MatchService\bin\Debug\net11.0\MatchService.dll'
    if (-not $script:ServiceBuilt) {
        Invoke-Logged 'Building the match service' 'dotnet' @('build', "`"$(Join-Path $Root 'src\MatchService')`"", '--nologo', '--verbosity', 'quiet') -Minutes 3 -QuietMinutes 3 -Name 'service-build'
        $script:ServiceBuilt = $true
    }
    $Receiver = @{ Url = "$($BadCertificate ? 'https' : 'http')://localhost:$(Get-FreePort)"; Reports = Join-Path $Work $Name; Log = "$Work\$Name-service.log" }
    $env:Crashes__Folder = $Receiver.Reports
    $env:ASPNETCORE_URLS = $Receiver.Url
    if ($BadCertificate) {
        $Request = [Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=localhost', [Security.Cryptography.RSA]::Create(2048), [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
        $Names = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new()
        $Names.AddDnsName('localhost')
        $Request.CertificateExtensions.Add($Names.Build())
        $Certificate = $Request.CreateSelfSigned((Get-Date).AddDays(-1), (Get-Date).AddDays(1))
        [IO.File]::WriteAllBytes("$Work\$Name.pfx", $Certificate.Export('Pfx', 'test'))
        $env:ASPNETCORE_Kestrel__Certificates__Default__Path = "$Work\$Name.pfx"
        $env:ASPNETCORE_Kestrel__Certificates__Default__Password = 'test'
    }
    try {
        $Service = Start-Process dotnet -PassThru -WindowStyle Hidden -RedirectStandardOutput $Receiver.Log -RedirectStandardError "$($Receiver.Log).errors" -ArgumentList "`"$Dll`""
        $Started.Add($Service)
    }
    finally { $env:Crashes__Folder = $env:ASPNETCORE_URLS = $env:ASPNETCORE_Kestrel__Certificates__Default__Path = $env:ASPNETCORE_Kestrel__Certificates__Default__Password = $null }
    $Deadline = (Get-Date).AddSeconds(30)
    while ((Invoke-RestMethod "$($Receiver.Url)/health" -TimeoutSec 2 -SkipCertificateCheck -ErrorAction SilentlyContinue) -ne 'ok') {
        if ($Service.HasExited -or (Get-Date) -gt $Deadline) { throw "The match service for crash reports didn't start. See $($Receiver.Log)." }
        Start-Sleep -Milliseconds 300
    }
    $Receiver
}

function Get-Report([hashtable] $Receiver) { Get-ChildItem $Receiver.Reports -Filter '*.uecrash' -ErrorAction SilentlyContinue | Select-Object -First 1 }

# Waits for a report, and checks that it can be read.
function Confirm-Report([hashtable] $Receiver, [string] $Name, [string] $Else) {
    $Deadline = (Get-Date).AddSeconds(60)
    while (-not ($Report = Get-Report $Receiver)) {
        if ((Get-Date) -gt $Deadline) { throw "No crash report arrived within 60 s.$Else The receiver's log is $($Receiver.Log)." }
        Start-Sleep -Milliseconds 500
    }
    Write-Output "  its report arrived, $([int] ($Report.Length / 1000)) KB"
    $Text = & (Join-Path $PSScriptRoot 'read-crash.ps1') $Report.FullName
    Set-Content "$Work\$Name-report.txt" $Text
    $Line = $Text | Where-Object { $_ -match 'CrashOnPurpose.*CrashReports\.cpp:\d+' } | Select-Object -First 1
    if (-not $Line) { throw "The report doesn't name the line that crashed it. See $Work\$Name-report.txt." }
    Write-Output "  it names $([regex]::Match($Line, 'CrashReports\.cpp:\d+').Value)"
}

function Test-Crash {
    $Receiver = Start-Receiver 'crash-reports'
    $UserDir = New-UserDir 'crash' "$($Receiver.Url)/crashes"
    $env:SWEEPSNIPE_TEST_CRASH = 'Menu'
    # Unattended, the crash client sends without asking.
    try { $Game = Start-Game $UserDir @('-unattended') }
    finally { $env:SWEEPSNIPE_TEST_CRASH = $null }
    if (-not $Game.WaitForExit(90000)) { throw "The Shipping build didn't crash at the main menu when asked to. Perhaps it never got there." }
    Write-Output '  crashed at the main menu, as asked'
    Confirm-Report $Receiver 'crash' (Get-Crash $UserDir)

    # The same crash again, to someone posing as the service.
    $Impostor = Start-Receiver 'impostor' -BadCertificate
    $Folder = (Get-ChildItem "$UserDir\Saved\Crashes" -Directory | Select-Object -First 1).FullName
    $Settings = "$Folder\CrashReportClient.ini"
    Set-Content $Settings ((Get-Content $Settings) -replace '^DataRouterUrl=.*', "DataRouterUrl=`"$($Impostor.Url)/crashes`"")
    $Client = Start-Process (Join-Path $Packaged 'Shipping\Windows\Engine\Binaries\Win64\CrashReportClient.exe') -PassThru -ArgumentList "`"$Folder`"", '-Unattended', '-AppName=UE-SweepSnipe', "-abslog=`"$Work\impostor-client.log`""
    $Started.Add($Client)
    if (-not $Client.WaitForExit(60000)) { throw "The crash client didn't end within 60 s. See $Work\impostor-client.log." }
    if (Get-Report $Impostor) { throw "The crash client sent a report to a server with a certificate nobody trusts." }
    if (-not (Select-String -LiteralPath "$Work\impostor-client.log" -Pattern 'SSL peer certificate' -Quiet)) { throw "The crash client sent nothing, but not because of the certificate. See $Work\impostor-client.log." }
    Write-Output '  and refuses a server with a bad certificate'
}

function Test-Ensure {
    $Receiver = Start-Receiver 'ensure-reports'
    $UserDir = New-UserDir 'ensure' "$($Receiver.Url)/crashes"
    $Log = "$Work\ensure.log"
    # Attended, as a player's game is.
    $Game = Start-Game $UserDir @('-ExecCmds="debug ensure"', "-abslog=`"$Log`"") 'Development'
    # The engine looks up the call stack for the log, and the first time after a build that can take a while.
    $Waited = [Diagnostics.Stopwatch]::StartNew()
    $Deadline = (Get-Date).AddSeconds(180)
    while (-not ((Test-Path $Log) -and (Select-String -LiteralPath $Log -Pattern 'Ensure condition failed' -Quiet))) {
        if ($Game.HasExited -or (Get-Date) -gt $Deadline) { throw "There was no ensure in the Development build. See $Log." }
        Start-Sleep -Milliseconds 500
    }
    Write-Output "  an ensure, $([int] $Waited.Elapsed.TotalSeconds) s after it was started"
    # When it's sent, it arrives in about 3 s.
    if ($Game.WaitForExit(12000)) { throw "The Development build ended at an ensure (exit code $($Game.ExitCode)). See $Log." }
    if ((Get-Report $Receiver) -or (Get-ChildItem "$UserDir\Saved\Crashes" -ErrorAction SilentlyContinue)) { throw "An ensure was reported without asking the player. See $Log." }
    Write-Output '  it went on, and nothing was sent'
    $Game.Kill()
}

function Test-Server {
    $Receiver = Start-Receiver 'server-reports'
    docker rm --force $Container 2>$null | Out-Null
    # As the service starts one, but for the crash.
    docker run --detach --init --name $Container --env SWEEPSNIPE_ALLOW_ANYONE=1 --env "MAP=/Game/Maps/$Map" --env MAX_LIFE_SECONDS=300 `
        --env SWEEPSNIPE_TEST_CRASH=Ready --env "SWEEPSNIPE_SERVICE_URL=$($Receiver.Url -replace 'localhost', 'host.docker.internal')" $ServerImage | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Starting the server failed (exit code $LASTEXITCODE)." }
    $Deadline = (Get-Date).AddSeconds(120)
    while ((docker inspect $Container --format '{{.State.Running}}') -eq 'true') {
        if ((Get-Date) -gt $Deadline) { throw "The server didn't crash and end within 2 minutes: $((docker logs --tail 5 $Container 2>&1) -join ' | ')" }
        Start-Sleep -Milliseconds 500
    }
    $Output = docker logs $Container 2>&1
    Set-Content "$Work\server-crash-output.log" $Output
    docker rm $Container | Out-Null
    if (-not ($Output -match 'Signal 11 caught')) { throw "The server ended, but not by the crash: $(($Output | Select-Object -Last 5) -join ' | ')" }
    Write-Output '  crashed once it was ready, as asked'
    Confirm-Report $Receiver 'server-crash' " See $Work\server-crash-output.log."
}

# A port nothing listens on, in place of the match service: the packaged game would ask the real one.
$Nowhere = 'http://127.0.0.1:9'
$HasMutex = $false
$ServiceBuilt = $false
$Failed = $false
try {
    # The folder below is this script's alone, so only one at a time.
    $script:Mutex = [Threading.Mutex]::new($false, 'SweepSnipeTestPackage')
    try { $script:HasMutex = $Mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $script:HasMutex = $true }
    if (-not $HasMutex) { throw 'This script is already running.' }
    docker version --format '{{.Server.Version}}' 2>&1 | Out-Null
    if ($LASTEXITCODE -ne 0 -and $NeedsServer) { throw "Docker isn't running, and the match's server needs it." }
    # The last run's. Git ignores it, and nothing but this script writes there.
    if (Test-Path $Work) { Remove-Item $Work -Recurse -Force }
    New-Item -ItemType Directory $Work | Out-Null

    $Configurations = @(if ($NeedsDevelopment) { 'Development' }; if ('Shipping' -in $Tests -or 'Crash' -in $Tests) { 'Shipping' })
    $Source = & (Join-Path $PSScriptRoot 'get-source-id.ps1')
    if (-not $SkipPackage) {
        $EditorArguments = @(if ($SkipEditorBuild) { '-SkipEditorBuild' })
        foreach ($Configuration in $Configurations) {
            if ((Get-GameSource $Configuration) -eq $Source) { Write-Output "Package $Configuration`: done before"; continue }
            Write-Output "Package $Configuration`: starting"
            $Since = [Diagnostics.Stopwatch]::StartNew()
            Invoke-Logged "Packaging $Configuration" 'pwsh' (@('-NoProfile', '-File', "`"$(Join-Path $PSScriptRoot 'package.ps1')`"", '-Configuration', $Configuration, '-NoZip', '-EngineDir', "`"$EngineDir`"") + $EditorArguments) `
                -Minutes 60 -QuietMinutes 15 -Name "package-$Configuration" -OnLine { param($Line) if ($Line -match '^ERROR: |: error |: fatal error ') { Write-Output "  $Line" } }
            Write-Output "Package $Configuration`: done in $([int] $Since.Elapsed.TotalSeconds) s"
            $EditorArguments = @('-SkipEditorBuild')
        }
        if ($NeedsServer) {
            if ((Get-ServerSource) -eq $Source) { Write-Output 'Server: built before' }
            else {
                Write-Output 'Server: building'
                $Since = [Diagnostics.Stopwatch]::StartNew()
                # Docker writes its progress as errors.
                Invoke-Logged 'Building the server' 'pwsh' @('-NoProfile', '-Command', "`"& '$(Join-Path $PSScriptRoot 'server\build.ps1')' 2>&1; exit `$LASTEXITCODE`"") -Minutes 90 -QuietMinutes 20 -Name 'server'
                Write-Output "Server: done in $([int] $Since.Elapsed.TotalSeconds) s"
            }
        }
    }

    # A game and a server from other code may not understand each other, which would look like a bug.
    $Found = @{}
    foreach ($Configuration in $Configurations) { $Found["the $Configuration game"] = Get-GameSource $Configuration }
    if ($NeedsServer) { $Found["the server image $ServerImage"] = Get-ServerSource }
    foreach ($What in $Found.Keys) { if (-not $Found[$What]) { throw "There's no source ID for $What. Run without -SkipPackage." } }
    if (@($Found.Values | Select-Object -Unique).Count -gt 1) { throw "These aren't from the same code: $(($Found.GetEnumerator() | ForEach-Object { "$($_.Key) is from $($_.Value)" }) -join ', '). Run without -SkipPackage." }
    if (@($Found.Values)[0] -ne $Source) { Write-Output "Note: what's tested is from source $(@($Found.Values)[0]), and the code here is $Source" }

    foreach ($Test in $Tests | Select-Object -Unique) {
        Write-Output "$Test`: starting"
        $Since = [Diagnostics.Stopwatch]::StartNew()
        & "Test-$Test"
        Write-Output "$Test`: passed in $([int] $Since.Elapsed.TotalSeconds) s"
    }
    Write-Output "ALL PASSED in $([int] $Clock.Elapsed.TotalSeconds) s: $($Tests -join ', '), from source $(@($Found.Values)[0])"
}
catch {
    Write-Output "FAILED after $([int] $Clock.Elapsed.TotalSeconds) s: $($_.Exception.Message)"
    $Failed = $true
}
finally {
    # Only what this started.
    foreach ($Process in $Started) { if (-not $Process.HasExited) { $Process.Kill($true) } }
    if ($HasMutex -and $NeedsServer) {
        # Still there if something went wrong.
        if (docker ps --all --quiet --filter "name=^$Container$") {
            docker logs $Container *> "$Work\server-output.log"
            docker rm --force $Container | Out-Null
        }
    }
}
exit ([int] $Failed)
