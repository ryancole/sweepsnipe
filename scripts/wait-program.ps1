# For check.ps1, benchmark.ps1 and restore-epic-content.ps1, which run this file in their own scope.

# Waits for a program while reading its log, and calls $OnLine with each new line. Returns when it ends, or at the first line
# matching $Until. Rather than leave anyone waiting for nothing, it stops the program and throws when the log has a line
# matching $Fatal, gets nothing new for $QuietMinutes, or the whole takes longer than $Minutes. Delete the last run's log
# before starting the program, and read ExitCode afterwards.
function Wait-Program([string] $What, [Diagnostics.Process] $Process, [string] $Log, [double] $Minutes, [double] $QuietMinutes,
    [string] $Fatal = '=== Critical error: ===|Fatal error[:!]', [string] $Until, [scriptblock] $OnLine) {
    $null = $Process.Handle # Without this, PowerShell forgets the exit code.
    $Total = [Diagnostics.Stopwatch]::StartNew()
    $Quiet = [Diagnostics.Stopwatch]::StartNew()
    $Reader = $null
    $Rest = ''
    try {
        while ($true) {
            $Ended = $Process.HasExited # Before reading, so that the last lines are read too.
            if (-not $Reader -and (Test-Path $Log)) {
                $Share = [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
                $Reader = [IO.StreamReader]::new([IO.FileStream]::new($Log, [IO.FileMode]::Open, [IO.FileAccess]::Read, $Share))
            }
            $New = if ($Reader) { $Reader.ReadToEnd() } else { '' }
            if ($New) {
                $Quiet.Restart()
                $Lines = ($Rest + $New) -split '\r?\n'
                $Rest = $Lines[-1] # Perhaps half a line.
                if ($Ended) { $Rest = '' } else { $Lines = @($Lines | Select-Object -SkipLast 1) }
                foreach ($Line in $Lines) {
                    if ($OnLine) { & $OnLine $Line }
                    if ($Fatal -and $Line -match $Fatal) { throw "$What crashed: $Line See $Log." }
                    if ($Until -and $Line -match $Until) { return }
                }
            }
            if ($Ended) {
                if ($Until) { throw "$What ended too early (exit code $($Process.ExitCode)). See $Log." }
                return
            }
            if ($Quiet.Elapsed.TotalMinutes -gt $QuietMinutes) { throw "$What hung: nothing new in $Log for $QuietMinutes minutes." }
            if ($Total.Elapsed.TotalMinutes -gt $Minutes) { throw "$What took over $Minutes minutes. See $Log." }
            Start-Sleep -Milliseconds 500
        }
    }
    catch {
        if (-not $Process.HasExited) { $Process.Kill($true) }
        throw
    }
    finally {
        if ($Reader) { $Reader.Dispose() }
    }
}
