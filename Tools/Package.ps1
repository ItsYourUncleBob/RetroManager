<#
.SYNOPSIS
    Builds the Release program and assembles a package folder (and optionally a zip) under Build\Package.
.DESCRIPTION
    Builds Win64-Release through Tools\Build.ps1, runs the tests unless -SkipTests, and assembles
    Build\Package\RetroManager-<version or date>\ with:
      RetroManager.exe, README.md, LICENSE, THIRD-PARTY-NOTICES.md,
      Assets\      the library's assets (fonts, icons, themes, keymaps),
      App\Assets\  the application's assets (system table, icons, help pages),
      Licenses\    the full licence texts of the third-party components, one folder each.
    The program finds Assets and App\Assets by searching from its own folder upwards, so this layout runs from anywhere.
    Nothing is written outside Build\. Nothing is copied from LocalFiles, LocalTestData, any *.local.h, test programs, PDBs or test data
    (only the files named in this script are copied, and a last check refuses a package that holds one of those).
    It ends with a list of the files and their sizes.
.PARAMETER SkipTests
    Do not run the tests (the build is still done).
.PARAMETER Zip
    Also make Build\Package\RetroManager-<version or date>.zip.
.PARAMETER Version
    The name part after "RetroManager-" (default: git describe --always --dirty of this repository, else today's date).
.PARAMETER LibraryRoot
    The GenericDataEditor folder. Default: ..\GenericDataEditor next to this repository.
.EXAMPLE
    Tools\Package.ps1 -SkipTests
.EXAMPLE
    Tools\Package.ps1 -Zip
#>
[CmdletBinding()]
param(
    [switch]$SkipTests,
    [switch]$Zip,
    [string]$Version,
    [string]$LibraryRoot
)

$ErrorActionPreference = 'Stop'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not $LibraryRoot) { $LibraryRoot = Join-Path $RepoRoot '..\GenericDataEditor' }
if (-not (Test-Path $LibraryRoot)) { throw "GenericDataEditor was not found at '$LibraryRoot' (pass -LibraryRoot)." }
$LibraryRoot = (Resolve-Path $LibraryRoot).Path

# --- the warning about the credentials -----------------------------------------------------------------------------------------
# Only the existence of the git-ignored credentials header is tested; the file is never opened and nothing from it is printed.
$credentialHeaders = @(Get-ChildItem -Path (Join-Path $RepoRoot 'App\Src') -Recurse -Filter '*.local.h' -File -ErrorAction SilentlyContinue)
$hasCredentials = $credentialHeaders.Count -gt 0

# --- build and test --------------------------------------------------------------------------------------------------------------
$build = Join-Path $PSScriptRoot 'Build.ps1'
$buildArgs = @{ Preset = 'Win64-Release' }
if (-not $SkipTests) { $buildArgs.Test = $true }
& $build @buildArgs
if ($LASTEXITCODE -ne 0) { Write-Error "Tools\Build.ps1 failed with exit code $LASTEXITCODE; no package was made."; exit $LASTEXITCODE }

$exe = Join-Path $RepoRoot 'Build\Win64-Release\Bin\RetroManager.exe'
if (-not (Test-Path $exe)) { throw "The Release program was not built: $exe" }

# --- the name --------------------------------------------------------------------------------------------------------------------
if (-not $Version) {
    $described = $null
    try { $described = (& git -C $RepoRoot describe --always --dirty 2>$null) } catch { }
    if ($LASTEXITCODE -eq 0 -and $described) { $Version = ($described | Select-Object -First 1).Trim() } else { $Version = (Get-Date -Format 'yyyyMMdd') }
}
if ($Version -notmatch '^[A-Za-z0-9._-]+$') { throw "The version '$Version' may only hold letters, digits, '.', '_' and '-'." }

$packageRoot = Join-Path $RepoRoot 'Build\Package'
$name = "RetroManager-$Version"
$target = Join-Path $packageRoot $name
# Never remove or write anything but a folder directly below Build\Package.
if ((Split-Path -Parent $target) -ne $packageRoot) { throw "Refusing to use '$target'." }
New-Item -ItemType Directory -Force -Path $packageRoot | Out-Null
if (Test-Path $target) { Remove-Item -Recurse -Force $target }
New-Item -ItemType Directory -Force -Path $target | Out-Null

function Copy-One([string]$from, [string]$toRelative) {
    if (-not (Test-Path $from -PathType Leaf)) { throw "A file for the package is missing: $from" }
    $to = Join-Path $target $toRelative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $to) | Out-Null
    Copy-Item -LiteralPath $from -Destination $to
}

function Copy-Tree([string]$fromFolder, [string]$toRelative) {
    if (-not (Test-Path $fromFolder -PathType Container)) { throw "A folder for the package is missing: $fromFolder" }
    $to = Join-Path $target $toRelative
    New-Item -ItemType Directory -Force -Path $to | Out-Null
    Copy-Item -Path (Join-Path $fromFolder '*') -Destination $to -Recurse -Force
}

# --- the files -------------------------------------------------------------------------------------------------------------------
Copy-One $exe 'RetroManager.exe'
Copy-One (Join-Path $RepoRoot 'README.md') 'README.md'
Copy-One (Join-Path $RepoRoot 'LICENSE') 'LICENSE'
Copy-One (Join-Path $RepoRoot 'THIRD-PARTY-NOTICES.md') 'THIRD-PARTY-NOTICES.md'
Copy-Tree (Join-Path $LibraryRoot 'Assets') 'Assets'
Copy-Tree (Join-Path $RepoRoot 'App\Assets') 'App\Assets'

# The full licence texts of the third-party components (the notices name these places).
$licences = [ordered]@{
    'SDL3'          = @('External\SDL3\LICENSE.txt')
    'SDL3_ttf'      = @('External\SDL3_ttf\LICENSE.txt')
    'FreeType'      = @('External\SDL3_ttf\external\freetype\LICENSE.TXT', 'External\SDL3_ttf\external\freetype\docs\FTL.TXT')
    'HarfBuzz'      = @('External\SDL3_ttf\external\harfbuzz\COPYING')
    'hidapi'        = @('External\SDL3\src\hidapi\LICENSE-bsd.txt')
    'yuv2rgb'       = @('External\SDL3\src\video\yuv2rgb\LICENSE')
    'yyjson'        = @('Src\ThirdParty\yyjson\LICENSE')
    'plutovg'       = @('Src\ThirdParty\plutovg\LICENSE', 'Src\ThirdParty\plutovg\source\FTL.TXT')
    'lunasvg'       = @('Src\ThirdParty\lunasvg\LICENSE')
    'md4c'          = @('Src\ThirdParty\md4c\LICENSE.md')
    'pugixml'       = @('Src\ThirdParty\pugixml\LICENSE.md')
    'miniz'         = @('Src\ThirdParty\miniz\LICENSE')
    'Inter'         = @('Assets\Fonts\Inter\LICENSE.txt')
    'JetBrainsMono' = @('Assets\Fonts\JetBrainsMono\OFL.txt')
    'MaterialSymbols' = @('Assets\Icons\LICENSE')
}
foreach ($component in $licences.Keys) {
    foreach ($relative in $licences[$component]) {
        Copy-One (Join-Path $LibraryRoot $relative) (Join-Path "Licenses\$component" (Split-Path -Leaf $relative))
    }
}

# --- the assets the program reads beside its exe (it prefers these over any source tree) ---------------------------------------------
foreach ($needed in @('Assets\Fonts', 'App\Assets\Data\Systems.json', 'App\Assets\Help')) {
    if (-not (Test-Path -LiteralPath (Join-Path $target $needed))) {
        Remove-Item -Recurse -Force $target
        throw "The package lacks '$needed', which the program looks for beside RetroManager.exe."
    }
}

# --- a last check: nothing that must not travel ------------------------------------------------------------------------------------
$all = @(Get-ChildItem -Path $target -Recurse -File -Force)
$bad = @($all | Where-Object {
    $_.Name -like '*.pdb' -or $_.Name -like '*.local.h' -or $_.Name -like '*Tests*.exe' -or $_.Name -like '*.ilk' -or
    $_.FullName -match '\\(LocalFiles|LocalTestData|Tests)\\'
})
if ($bad.Count -gt 0) {
    Remove-Item -Recurse -Force $target
    throw ("The package would hold files that must not be in it: " + (($bad | ForEach-Object { $_.FullName.Substring($target.Length + 1) }) -join ', '))
}

# --- the zip -----------------------------------------------------------------------------------------------------------------------
$zipPath = $null
if ($Zip) {
    $zipPath = Join-Path $packageRoot "$name.zip"
    if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
    Compress-Archive -Path $target -DestinationPath $zipPath
}

# --- the list ----------------------------------------------------------------------------------------------------------------------
Write-Host ''
Write-Host "Package: $target"
$total = 0
foreach ($file in ($all | Sort-Object FullName)) {
    $total += $file.Length
    Write-Host ('{0,12:N0}  {1}' -f $file.Length, $file.FullName.Substring($target.Length + 1))
}
Write-Host ('{0} files, {1:N0} bytes ({2:N1} MB)' -f $all.Count, $total, ($total / 1MB))
if ($zipPath) { Write-Host ('Zip: {0} ({1:N0} bytes)' -f $zipPath, (Get-Item $zipPath).Length) }
if ($SkipTests) { Write-Host 'The tests were NOT run (-SkipTests).' }
if ($hasCredentials) {
    Write-Host -ForegroundColor Yellow 'WARNING: the git-ignored credentials header (*.local.h) exists in the source tree, so RetroManager.exe in this package has your ScreenScraper developer credentials compiled in. That is intended for a release you publish yourself: publish it deliberately. For a package that must not carry them, remove the header and build again.'
}
exit 0
