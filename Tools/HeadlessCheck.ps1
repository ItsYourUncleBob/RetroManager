<#
.SYNOPSIS
    Builds (unless -NoBuild) and runs the headless draw-list check of the RetroManager main window.
.DESCRIPTION
    Opens App\Tests\Data\SmallProject under SDL's dummy video driver in a fixed state (scale 1.0, 1280x800, GDDark, default layout,
    a game selected, tree expanded; then a mix layer selected) and compares the recorded draw list of every window with
    App\Tests\Expected\HeadlessEditor. -WriteExpected records those files again after an intended UI change (review the diff).
    The recorded text is kept under Build\<Preset>\HeadlessCheck. The same check runs as the ctest entry RetroManagerDrawListCheck.
    The exit code is 0 only when the check passes.
.EXAMPLE
    Tools\HeadlessCheck.ps1 -Preset Win64-Release
.EXAMPLE
    Tools\HeadlessCheck.ps1 -WriteExpected
#>
[CmdletBinding()]
param(
    [ValidateSet('Win64-Debug', 'Win64-Release')]
    [string]$Preset = 'Win64-Debug',
    [switch]$NoBuild,
    [switch]$WriteExpected
)

$ErrorActionPreference = 'Continue'
# $PSScriptRoot is <repo>\Tools: the repository root is the CMake source root.
$SourceRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$BuildDir = Join-Path $SourceRoot (Join-Path 'Build' $Preset)

if (-not $NoBuild) {
    & (Join-Path $PSScriptRoot 'Build.ps1') -Preset $Preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$Editor = Join-Path $BuildDir 'Bin\RetroManager.exe'
if (-not (Test-Path $Editor)) {
    Write-Host "RetroManager.exe was not found at $Editor (build the preset first, or drop -NoBuild)." -ForegroundColor Red
    exit 1
}

$OutDir = Join-Path $BuildDir 'HeadlessCheck\DrawLists'
$Arguments = @('--draw-list-check', (Join-Path $SourceRoot 'App\Tests\Expected\HeadlessEditor'), '--out', $OutDir)
if ($WriteExpected) { $Arguments += '--write-expected' }
# The fixed selections of the recordings (MainWindow.txt: a game, then MainWindowShowcase.txt: a mix layer).
$Arguments += @('--select', 'Games/Systems/snes/Example Quest', '--select-second', 'Scraper/Mixes/Marquee Mix/Logo')
$Arguments += (Join-Path $SourceRoot 'App\Tests\Data\SmallProject')
# The editor is a GUI-subsystem program on Windows: PowerShell waits for it (and sets $LASTEXITCODE) only when its output is piped.
& $Editor @Arguments | Out-Host
if ($LASTEXITCODE -eq 0) {
    Write-Host "HEADLESS CHECK PASSED ($Preset)" -ForegroundColor Green
    exit 0
}
Write-Host "HEADLESS CHECK FAILED ($Preset)" -ForegroundColor Red
exit 1
