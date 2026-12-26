<#
.SYNOPSIS
    Configures, builds and optionally tests RetroManager with a CMake preset.
.DESCRIPTION
    A thin wrapper around the build script of the GenericDataEditor library (a sibling repository), which does the
    Visual Studio set-up, configure, build and test steps for this repository.
.PARAMETER LibraryRoot
    The GenericDataEditor folder. Default: ..\GenericDataEditor next to this repository.
.EXAMPLE
    Tools\Build.ps1 -Preset Win64-Debug -Test
#>
[CmdletBinding()]
param(
    [ValidateSet('Win64-Debug', 'Win64-Release', 'Win64-Release-Static')]
    [string]$Preset = 'Win64-Debug',
    [switch]$Clean,
    [string]$Target,
    [switch]$ConfigureOnly,
    [switch]$Test,
    [string]$LibraryRoot
)

$ErrorActionPreference = 'Continue'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not $LibraryRoot) { $LibraryRoot = Join-Path $RepoRoot '..\GenericDataEditor' }
$LibraryBuild = Join-Path $LibraryRoot 'Tools\Build.ps1'
if (-not (Test-Path $LibraryBuild)) {
    Write-Error "GenericDataEditor was not found at '$LibraryRoot' (expected Tools\Build.ps1 there). Clone it next to this repository or pass -LibraryRoot."
    exit 1
}
$LibraryRoot = (Resolve-Path $LibraryRoot).Path

# A non-default library location reaches CMake through the environment (CMakeLists.txt reads GENERIC_DATA_EDITOR_ROOT).
if ($PSBoundParameters.ContainsKey('LibraryRoot')) { $env:GENERIC_DATA_EDITOR_ROOT = $LibraryRoot }
$Args2 = @{ SourceDir = $RepoRoot; Preset = $Preset }
if ($Clean) { $Args2.Clean = $true }
if ($Target) { $Args2.Target = $Target }
if ($ConfigureOnly) { $Args2.ConfigureOnly = $true }
if ($Test) { $Args2.Test = $true }
& $LibraryBuild @Args2
exit $LASTEXITCODE
