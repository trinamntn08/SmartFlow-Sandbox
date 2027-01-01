<#
.SYNOPSIS
Configures, builds, tests and installs SmartFlow Sandbox with the tools found on this PC.

.DESCRIPTION
Finds the newest Visual Studio (2022 or later) with C++ tools, a CMake that supports it, and the newest
Qt 6.5+ MSVC x64 kit. Each Visual Studio and Qt combination gets its own build folder, so changing
either one never reuses settings from the other.

.PARAMETER QtKit
Qt kit folder, such as D:/Qt/6.8.3/msvc2022_64. Default: QTDIR, then <drive>:\Qt and the user's Qt folder.

.PARAMETER Python
python.exe to package with the app. Default: the one CMake finds.

.PARAMETER Run
Starts the installed app at the end.

.EXAMPLE
powershell -ExecutionPolicy Bypass -File .\tools\build.ps1 -Run
#>
[CmdletBinding()]
param(
    [string]$QtKit,
    [string]$Python,
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$Config = 'Release',
    [string]$BuildDir,
    [string]$InstallDir,
    [switch]$SkipTests,
    [switch]$Run
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path -Parent $PSScriptRoot

function Find-VisualStudio {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $query = '-latest', '-products', '*', '-version', '[17.0,)',
                 '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
        $path = & $vswhere @query -property installationPath
        $version = & $vswhere @query -property installationVersion
        if ($path) {
            return [pscustomobject]@{ Path = $path; Major = ([version]$version).Major }
        }
    }
    throw 'Visual Studio 2022 or later was not found. Install it with the "Desktop development with C++" workload.'
}

# An older CMake may not know a newer Visual Studio, so take the first one that lists it as a generator.
function Find-CMake($visualStudio) {
    $candidates = @(
        (Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -First 1).Source
        (Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe')
        (Join-Path $visualStudio.Path 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) {
            $match = [regex]::Match((& $candidate --help) -join "`n", "Visual Studio $($visualStudio.Major) \d{4}")
            if ($match.Success) {
                return [pscustomobject]@{ Bin = Split-Path -Parent $candidate; Generator = $match.Value }
            }
        }
    }
    throw "No CMake that supports Visual Studio $($visualStudio.Major) was found. Install the latest CMake from cmake.org."
}

function Get-QtVersion($kit) {
    $file = Join-Path $kit 'lib\cmake\Qt6\Qt6ConfigVersionImpl.cmake'
    if (-not (Test-Path $file)) { $file = Join-Path $kit 'lib\cmake\Qt6\Qt6ConfigVersion.cmake' }
    if (Test-Path $file) {
        $match = [regex]::Match((Get-Content $file -Raw), 'set\(PACKAGE_VERSION "([\d.]+)"\)')
        if ($match.Success) { return [version]$match.Groups[1].Value }
    }
}

function Find-Qt($requested) {
    if (-not $requested) { $requested = $env:QTDIR }
    if ($requested) {
        $version = Get-QtVersion $requested
        if (-not $version) { throw "No Qt 6 kit was found in '$requested'. Expected a folder such as C:/Qt/6.8.3/msvc2022_64." }
        return [pscustomobject]@{ Path = (Resolve-Path $requested).Path; Version = $version }
    }
    $roots = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' } | ForEach-Object { $_.Name + 'Qt' })
    $roots += Join-Path $env:USERPROFILE 'Qt'
    $kit = $roots | Where-Object { Test-Path $_ } |
        ForEach-Object { Get-ChildItem (Join-Path $_ '6.*\msvc*_64') -Directory } |
        ForEach-Object { [pscustomobject]@{ Path = $_.FullName; Version = Get-QtVersion $_.FullName } } |
        Where-Object { $_.Version -ge [version]'6.5' } |
        Sort-Object Version -Descending | Select-Object -First 1
    if (-not $kit) { throw 'No Qt 6.5+ MSVC x64 kit was found. Pass its folder with -QtKit or set QTDIR.' }
    return $kit
}

function Invoke-Step($title, $program, $arguments) {
    Write-Host "`n== $title ==" -ForegroundColor Cyan
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$title failed (exit code $LASTEXITCODE)." }
}

$visualStudio = Find-VisualStudio
$cmake = Find-CMake $visualStudio
$qt = Find-Qt $QtKit
$cmakeExe = Join-Path $cmake.Bin 'cmake.exe'
if (-not $BuildDir) { $BuildDir = Join-Path $sourceDir "build/vs$($visualStudio.Major)-qt$($qt.Version)" }
if (-not $InstallDir) { $InstallDir = Join-Path $sourceDir 'build/install' }
# CMake reads a relative install prefix from its own working folder, so give it full paths.
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
$InstallDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InstallDir)

Write-Host "Compiler: $($cmake.Generator) ($($visualStudio.Path))"
Write-Host "CMake:    $cmakeExe"
Write-Host "Qt:       $($qt.Version) ($($qt.Path))"
Write-Host "Build:    $BuildDir"
Write-Host "Install:  $InstallDir"

$configure = '-S', $sourceDir, '-B', $BuildDir, '-G', $cmake.Generator, '-A', 'x64', "-DCMAKE_PREFIX_PATH=$($qt.Path.Replace('\', '/'))"
if ($Python) { $configure += "-DPython3_EXECUTABLE=$($Python.Replace('\', '/'))" }

Invoke-Step 'Configure' $cmakeExe $configure
Invoke-Step 'Build' $cmakeExe @('--build', $BuildDir, '--config', $Config, '--parallel', $env:NUMBER_OF_PROCESSORS)
if (-not $SkipTests) {
    Invoke-Step 'Test' (Join-Path $cmake.Bin 'ctest.exe') @('--test-dir', $BuildDir, '-C', $Config, '--output-on-failure')
}
Invoke-Step 'Install' $cmakeExe @('--install', $BuildDir, '--config', $Config, '--prefix', $InstallDir)

$app = Join-Path $InstallDir 'bin\smartflow-sandbox.exe'
Write-Host "`nReady: $app" -ForegroundColor Green
if ($Run) { & $app }
