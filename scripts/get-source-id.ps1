<#
.SYNOPSIS
    Prints an ID of the game's source and content as they are now, uncommitted changes included: Git's for src\SweepSnipe.

.DESCRIPTION
    package.ps1 and server\build.ps1 note it with what they make, so that test-package.ps1 can tell whether a game and a server are
    from the same code. Two builds of "19d2fe3-modified" needn't be.
#>
$ErrorActionPreference = 'Stop'

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
# In an index of its own, so that what's staged stays as it is. A copy, as Git then needn't read every file.
$Index = Join-Path ([IO.Path]::GetTempPath()) "sweepsnipe-index-$PID"
Copy-Item (git -C $Root rev-parse --path-format=absolute --git-path index) $Index
$env:GIT_INDEX_FILE = $Index
try {
    git -C $Root -c core.safecrlf=false add --all -- src/SweepSnipe
    if ($LASTEXITCODE -ne 0) { throw "Git can't read src\SweepSnipe." }
    $Tree = git -C $Root write-tree --prefix=src/SweepSnipe/
    if ($LASTEXITCODE -ne 0) { throw "Git can't read src\SweepSnipe." }
    $Tree.Substring(0, 12)
}
finally {
    $env:GIT_INDEX_FILE = $null
    Remove-Item $Index, "$Index.lock" -ErrorAction SilentlyContinue
}
