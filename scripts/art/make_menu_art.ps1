<#
.SYNOPSIS
    Makes the menus' pictures: the logo, the one behind Find a match, and the maps'.

.DESCRIPTION
    Renders etc\art\logo\*.svg with Microsoft Edge, as Slate can't draw their clipping and blur, and with -Screenshots cuts the
    maps' pictures out of screenshots. They go to Content\SweepSnipe\UI. Needs ffmpeg.

.PARAMETER Screenshots
    A folder with a screenshot of each map to do, 1920x1080 and without the menus, named after the map, such as Drydock.png.

.PARAMETER Top
    How far down in the screenshots the picture starts, in pixels. It's 384 of their 1080 high.
#>
[CmdletBinding()]
param(
    [string] $Screenshots,
    [ValidateRange(0, 696)]
    [int] $Top = 348
)

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Art = Join-Path $Root 'etc\art\logo'
$Out = Join-Path $Root 'src\SweepSnipe\Content\SweepSnipe\UI'
$Edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"

function Invoke-Ffmpeg([string] $From, [string] $Filter, [string] $To) {
    & ffmpeg -v error -y -i $From -vf $Filter -frames:v 1 $To
    if ($LASTEXITCODE) { throw "ffmpeg couldn't make $To." }
}

function Convert-Svg([string] $Name, [int] $Width, [int] $Height, [string] $To) {
    $Temp = Join-Path ([IO.Path]::GetTempPath()) "SweepSnipeArt-$([guid]::NewGuid())"
    New-Item -ItemType Directory $Temp | Out-Null
    try {
        $Shot = Join-Path $Temp 'Shot.png'
        $Browser = Start-Process $Edge -PassThru -ArgumentList '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
            "`"--user-data-dir=$Temp\Profile`"", "--window-size=$Width,$Height", "`"--screenshot=$Shot`"", "`"$(([uri] (Join-Path $Art "$Name.svg")).AbsoluteUri)`""
        if (-not $Browser.WaitForExit(40000)) { $Browser.Kill(); throw "Edge didn't finish with $Name.svg." }
        if (-not (Test-Path $Shot)) { throw "Edge made no picture of $Name.svg." }
        Copy-Item $Shot $To
    }
    finally {
        Remove-Item $Temp -Recurse -Force -ErrorAction SilentlyContinue
    }
}

# Large for elsewhere, such as Steam. The menus' is twice as big as it's drawn: any larger and it would shimmer, without mips.
$Logo = Join-Path $Art 'Logo.png'
Convert-Svg 'Logo' 1024 1024 $Logo
Invoke-Ffmpeg $Logo 'scale=128:128:flags=area' (Join-Path $Out 'Logo.png')
Convert-Svg 'FindMatch' 840 380 (Join-Path $Out 'FindMatch.png')

if ($Screenshots) {
    foreach ($Shot in Get-ChildItem $Screenshots -Filter *.png) {
        # Darker towards the left, behind the map's name.
        $Shade = '(0.13+0.82*pow(X/W,1.9))'
        Invoke-Ffmpeg $Shot.FullName "crop=1920:384:0:$Top,scale=920:184:flags=area,format=gbrp,geq=r='r(X,Y)*$Shade':g='g(X,Y)*$Shade':b='b(X,Y)*$Shade',format=rgb24" (Join-Path $Out "Map$($Shot.BaseName).png")
    }
}
