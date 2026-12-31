<#
.SYNOPSIS
    Puts Epic's mannequin into the project, from the Unreal Engine installed on this machine. Run it once after cloning.

.DESCRIPTION
    The game uses the mannequin's skeleton, physics and animations. They're Epic's, and may be shipped in a game but not
    published as they are, so git ignores them: src\SweepSnipe\Content\Characters\Mannequins and etc\art\soldier\Rig.fbx.

    Most are copied from the engine's templates; scripts\epic-content.txt lists them. The crouch animations come from the
    engine's MoverExamples plugin, and need the editor to point them at our skeleton. It does that in a small project of its
    own in the temp folder, so the game needn't be built yet and its editor can stay open.

    The engine is found from the project's EngineAssociation in the registry unless -EngineDir is given.

.EXAMPLE
    .\scripts\restore-epic-content.ps1
    Restores it if any of it is missing.

.EXAMPLE
    .\scripts\restore-epic-content.ps1 -Force
    Replaces what's there. Close the editor first.
#>
[CmdletBinding()]
param(
    [switch] $Force,

    # Only stop with an error if any of it is missing. Other scripts use this.
    [switch] $Check,

    # Engine root (the folder containing Engine\). Found from the registry when omitted.
    [string] $EngineDir
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'wait-program.ps1')

$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectFile = Join-Path $Root 'src\SweepSnipe\SweepSnipe.uproject'
$Mannequins = 'Content\Characters\Mannequins'
$Target = Join-Path $Root "src\SweepSnipe\$Mannequins"
$Rig = Join-Path $Root 'etc\art\soldier\Rig.fbx'
$CrouchNames = 'Entry', 'Exit', 'Idle', 'Walk_Bwd', 'Walk_Fwd', 'Walk_Left', 'Walk_Right' | ForEach-Object { "MM_Unarmed_Crouch_$_.uasset" }

$Files = Get-Content (Join-Path $PSScriptRoot 'epic-content.txt') | Where-Object { $_ -and $_ -notlike '#*' } | ForEach-Object {
    $Hash, $Path = $_ -split '  ', 2
    [pscustomobject]@{ Hash = $Hash; Path = $Path }
}
$Wanted = @($Files.Path) + @($CrouchNames | ForEach-Object { "Anims/Crouch/$_" }) | ForEach-Object { Join-Path $Target $_ }
$Missing = @($Wanted + $Rig | Where-Object { -not (Test-Path $_) })
if ($Check) {
    if ($Missing) {
        throw "Epic's mannequin isn't in the project ($($Missing.Count) files missing). Run scripts\restore-epic-content.ps1 first."
    }
    return
}
if (-not $Missing -and -not $Force) {
    Write-Host 'Nothing is missing.'
    return
}

if (-not $EngineDir) {
    $Association = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineDir = @(
        (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$Association
        (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    ) | Where-Object { $_ } | Select-Object -First 1
    if (-not $EngineDir) {
        throw "Couldn't find Unreal Engine $Association in the registry. Pass -EngineDir <engine root>."
    }
}
$Editor = Join-Path $EngineDir 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Templates = Join-Path $EngineDir 'Templates\TemplateResources\High\Characters\Content\Mannequins'
$Crouch = Join-Path $EngineDir 'Engine\Plugins\Experimental\MoverExamples\Content\Characters\Mannequins\Animations\Manny'
if (-not (Test-Path $Editor)) {
    throw "UnrealEditor-Cmd.exe not found under $EngineDir."
}
if (-not (Test-Path $Templates)) {
    throw "The engine's templates aren't installed. In the Epic Games Launcher, open the engine's Options and tick ""Templates and Feature Packs""."
}
if (-not (Test-Path $Crouch)) {
    throw "The engine's MoverExamples plugin isn't there: $Crouch"
}

# Laid out like the repository, as export_soldier_rig.py finds etc\art from the project's folder.
$Work = Join-Path ([IO.Path]::GetTempPath()) "sweepsnipe-epic-$PID"
$WorkProject = Join-Path $Work 'src\Restore'
$WorkMannequins = Join-Path $WorkProject $Mannequins
try {
    foreach ($File in $Files) {
        $Source = Join-Path $Templates $File.Path
        if (-not (Test-Path $Source)) {
            throw "This engine's mannequin has no $($File.Path)."
        }
        if ((Get-FileHash $Source -Algorithm SHA256).Hash -ne $File.Hash) {
            Write-Warning "This engine has another version of $($File.Path)."
        }
        $Copy = Join-Path $WorkMannequins $File.Path
        New-Item -ItemType Directory -Force (Split-Path $Copy) | Out-Null
        Copy-Item $Source $Copy
    }
    $WorkCrouch = New-Item -ItemType Directory -Force (Join-Path $WorkMannequins 'Anims\Crouch')
    $CrouchNames | ForEach-Object { Copy-Item (Join-Path $Crouch $_) $WorkCrouch }
    New-Item -ItemType Directory -Force (Join-Path $WorkProject 'Config'), (Join-Path $Work 'etc\art\soldier') | Out-Null
    @{ FileVersion = 3; Plugins = @(@{ Name = 'PythonScriptPlugin'; Enabled = $true }) } | ConvertTo-Json -Depth 3 |
        Set-Content (Join-Path $WorkProject 'Restore.uproject')
    # The crouch animations refer to the plugin's own copy of the mannequin.
    @'
[CoreRedirects]
+PackageRedirects=(OldName="/MoverExamples/Characters/Mannequins/Meshes/",NewName="/Game/Characters/Mannequins/Meshes/",MatchSubstring=true)
+PackageRedirects=(OldName="/MoverExamples/Characters/Mannequins/Animations/Manny/",NewName="/Game/Characters/Mannequins/Anims/Crouch/",MatchSubstring=true)
'@ | Set-Content (Join-Path $WorkProject 'Config\DefaultEngine.ini')

    Write-Host 'Preparing the crouch animations and the rig in the editor. This takes a minute or so...'
    $Log = Join-Path $Work 'editor.log'
    $Process = Start-Process $Editor -PassThru -WindowStyle Hidden -ArgumentList "`"$(Join-Path $WorkProject 'Restore.uproject')`"", '-run=pythonscript',
        "-script=`"$(Join-Path $PSScriptRoot 'editor\restore_epic_content.py')`"", '-unattended', '-nosplash', '-nullrhi', "-abslog=`"$Log`""
    Wait-Program 'The editor' $Process $Log -Minutes 15 -QuietMinutes 5
    $NewRig = Join-Path $Work 'etc\art\soldier\Rig.fbx'
    if (-not (Select-String -Path $Log -Pattern 'EPIC CONTENT READY' -Quiet) -or -not (Test-Path $NewRig)) {
        Select-String -Path $Log -Pattern 'Error:' | Select-Object -Last 15 | ForEach-Object { Write-Host $_.Line }
        throw "The editor couldn't prepare them (exit code $($Process.ExitCode))."
    }

    # Only now, so that a failure leaves the project as it was.
    New-Item -ItemType Directory -Force $Target | Out-Null
    Copy-Item (Join-Path $WorkMannequins '*') $Target -Recurse -Force
    Copy-Item $NewRig $Rig -Force
}
finally {
    if (Test-Path $Work) {
        Remove-Item $Work -Recurse -Force
    }
}
Write-Host "Restored Epic's mannequin: $($Wanted.Count) assets and Rig.fbx."
