<#
    bootstrap-toolchain.ps1

    Downloads a self-contained, Visual-Studio-free C++ toolchain into
    ./toolchain so CreativeWaves can be built with MinGW + CMake + Ninja.

    Installs:
      * MinGW-w64 (UCRT, GCC) - g++, gcc, windres, ar, ...
      * CMake (portable)
      * Ninja (single exe)

    Re-running is cheap: anything already extracted is skipped.
    Delete the ./toolchain folder to fully reset.
#>
[CmdletBinding()]
param(
    [string]$Root = (Join-Path $PSScriptRoot '..\toolchain')
)

$ErrorActionPreference = 'Stop'
$ProgressPreference     = 'SilentlyContinue'   # massively speeds up Invoke-WebRequest

$Root = [System.IO.Path]::GetFullPath($Root)
$dl   = Join-Path $Root 'downloads'
New-Item -ItemType Directory -Force -Path $dl | Out-Null

# Pinned versions (resolved from each project's "latest" release).
$mingwUrl = 'https://github.com/brechtsanders/winlibs_mingw/releases/download/16.1.0posix-14.0.0-ucrt-r3/winlibs-x86_64-posix-seh-gcc-16.1.0-mingw-w64ucrt-14.0.0-r3.zip'
$cmakeUrl = 'https://github.com/Kitware/CMake/releases/download/v4.3.3/cmake-4.3.3-windows-x86_64.zip'
$ninjaUrl = 'https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip'

function Get-Cached([string]$url, [string]$file) {
    $path = Join-Path $dl $file
    if (Test-Path $path) {
        Write-Host "  cached: $file"
    } else {
        Write-Host "  downloading: $file ..."
        Invoke-WebRequest -Uri $url -OutFile $path -UseBasicParsing
    }
    return $path
}

function Expand-Once([string]$zip, [string]$dest, [string]$marker) {
    if (Test-Path $marker) {
        Write-Host "  already extracted: $(Split-Path $dest -Leaf)"
        return
    }
    Write-Host "  extracting: $(Split-Path $zip -Leaf) ..."
    Expand-Archive -Path $zip -DestinationPath $dest -Force
}

Write-Host "Toolchain root: $Root"

# --- MinGW-w64 -------------------------------------------------------------
$z = Get-Cached $mingwUrl 'mingw.zip'
Expand-Once $z $Root (Join-Path $Root 'mingw64\bin\g++.exe')   # zip contains top-level mingw64\

# --- CMake -----------------------------------------------------------------
$z = Get-Cached $cmakeUrl 'cmake.zip'
$cmakeMarker = Join-Path $Root 'cmake'
if (-not (Test-Path (Join-Path $cmakeMarker 'bin\cmake.exe'))) {
    Write-Host "  extracting: cmake.zip ..."
    $tmp = Join-Path $Root '_cmake_tmp'
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    Expand-Archive -Path $z -DestinationPath $tmp -Force
    $inner = Get-ChildItem $tmp -Directory | Select-Object -First 1
    Remove-Item -Recurse -Force $cmakeMarker -ErrorAction SilentlyContinue
    Move-Item $inner.FullName $cmakeMarker
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
} else {
    Write-Host "  already extracted: cmake"
}

# --- Ninja -----------------------------------------------------------------
$z = Get-Cached $ninjaUrl 'ninja.zip'
$ninjaDir = Join-Path $Root 'ninja'
Expand-Once $z $ninjaDir (Join-Path $ninjaDir 'ninja.exe')

# --- Report ----------------------------------------------------------------
$gpp   = Join-Path $Root 'mingw64\bin\g++.exe'
$cmake = Join-Path $Root 'cmake\bin\cmake.exe'
$ninja = Join-Path $Root 'ninja\ninja.exe'

Write-Host ""
Write-Host "Done. Versions:"
& $gpp --version   | Select-Object -First 1
& $cmake --version | Select-Object -First 1
"ninja $(& $ninja --version)"
Write-Host ""
Write-Host "These are referenced by build.ps1 / the CMake preset; no PATH changes needed."
